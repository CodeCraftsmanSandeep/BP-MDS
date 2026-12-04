#!/usr/bin/env python3
"""Hard stop Modal work before card charges.

Policy (aquin workspace):
  - If billed_cost (out-of-pocket this cycle) > 0 → STOP everything.
  - If estimated remaining credits < MIN_CREDITS_USD → STOP everything.
  - Always refuse to launch when guard fails.

Remaining credits are estimated from this month's billing summary:
  credits_applied = -adjustments['Credits']   (how much credit used so far)
  We cannot always read the wallet balance via CLI; when unknown we still
  enforce billed_cost == 0 and optional CREDIT_REMAINING_USD env override.

Usage:
  python modal_exp/credit_guard.py              # check + print JSON
  python modal_exp/credit_guard.py --stop       # check; stop all ephemeral apps if fail
  python modal_exp/credit_guard.py --require    # exit 1 if below floor (for wrappers)

Env:
  MODAL_MIN_CREDITS_USD   floor (default 20)
  MODAL_CREDIT_REMAINING  if set, trusted remaining wallet USD (overrides estimate)
"""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
from decimal import Decimal
from pathlib import Path

MIN_DEFAULT = Decimal("20")


def _activate_profile() -> None:
    subprocess.run(
        ["modal", "profile", "activate", "aquin"],
        check=False,
        capture_output=True,
    )


def billing_summary() -> dict:
    _activate_profile()
    out = subprocess.check_output(
        ["modal", "billing", "summary", "--json"], text=True
    )
    return json.loads(out)


def estimate_remaining(summary: dict) -> tuple[Decimal | None, str]:
    """Return (remaining_or_None, note)."""
    override = os.environ.get("MODAL_CREDIT_REMAINING", "").strip()
    if override:
        return Decimal(override), "from MODAL_CREDIT_REMAINING"

    # Persist last known wallet if user stamped it.
    stamp = Path(__file__).resolve().parent / "results" / "modal_credit_wallet.json"
    if stamp.is_file():
        try:
            data = json.loads(stamp.read_text())
            wallet = Decimal(str(data["wallet_usd"]))
            # credits applied this cycle
            credits_used = abs(Decimal(str(summary["adjustments"].get("credits", "0"))))
            # If stamp recorded wallet_at + credits_used_at, adjust.
            used_at = Decimal(str(data.get("credits_used_at_stamp", "0")))
            remaining = wallet - (credits_used - used_at)
            return remaining, f"from stamp {stamp.name} (wallet={wallet})"
        except Exception as e:
            return None, f"stamp unreadable: {e}"

    return None, "wallet unknown — enforce billed_cost==0 only; set spend limit $0 in dashboard"


def stop_all_ephemeral() -> list[str]:
    """Stop ephemeral Modal apps (running experiments). Deployed apps left alone."""
    _activate_profile()
    stopped: list[str] = []
    try:
        raw = subprocess.check_output(["modal", "app", "list", "--json"], text=True)
        apps = json.loads(raw)
    except Exception:
        return stopped
    for a in apps:
        state = (a.get("state") or "").lower()
        app_id = a.get("app_id") or a.get("App ID") or a.get("id")
        if not app_id:
            continue
        if state == "ephemeral":
            r = subprocess.run(
                ["modal", "app", "stop", app_id, "--yes"],
                capture_output=True,
                text=True,
            )
            stopped.append(f"{app_id}:{r.returncode}")
    return stopped


def evaluate() -> dict:
    min_credits = Decimal(os.environ.get("MODAL_MIN_CREDITS_USD", str(MIN_DEFAULT)))
    summary = billing_summary()
    billed = Decimal(str(summary.get("billed_cost", "0")))
    metered = Decimal(str(summary.get("metered_cost", "0")))
    credits_used = abs(Decimal(str(summary.get("adjustments", {}).get("credits", "0"))))
    remaining, rem_note = estimate_remaining(summary)

    ok = True
    reasons: list[str] = []
    if billed > 0:
        ok = False
        reasons.append(f"billed_cost=${billed} > 0 (card already charged this cycle)")
    if remaining is not None and remaining < min_credits:
        ok = False
        reasons.append(f"remaining_credits=${remaining} < floor ${min_credits}")

    return {
        "ok": ok,
        "min_credits_usd": str(min_credits),
        "billed_cost": str(billed),
        "metered_cost": str(metered),
        "credits_used_this_cycle": str(credits_used),
        "remaining_credits_usd": None if remaining is None else str(remaining),
        "remaining_note": rem_note,
        "reasons": reasons,
        "action_if_fail": "stop ephemeral apps + refuse new modal run",
        "dashboard_required": (
            "Set Workspace spend limit (out-of-pocket) to $0 on "
            "https://modal.com/settings/billing so Modal hard-stops before card charges."
        ),
    }


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--stop", action="store_true", help="stop ephemeral apps if guard fails")
    ap.add_argument("--require", action="store_true", help="exit 1 if below floor")
    ap.add_argument(
        "--stamp-wallet",
        type=str,
        default="",
        help="record current Modal credit wallet USD (from dashboard) for remaining estimate",
    )
    args = ap.parse_args()

    if args.stamp_wallet:
        summary = billing_summary()
        credits_used = abs(Decimal(str(summary.get("adjustments", {}).get("credits", "0"))))
        stamp = Path(__file__).resolve().parent / "results" / "modal_credit_wallet.json"
        stamp.parent.mkdir(parents=True, exist_ok=True)
        stamp.write_text(
            json.dumps(
                {
                    "wallet_usd": args.stamp_wallet,
                    "credits_used_at_stamp": str(credits_used),
                },
                indent=2,
            )
            + "\n"
        )
        print(json.dumps({"stamped": str(stamp), "wallet_usd": args.stamp_wallet}, indent=2))
        return 0

    status = evaluate()
    if (not status["ok"]) and args.stop:
        status["stopped"] = stop_all_ephemeral()
    print(json.dumps(status, indent=2))
    if args.require and not status["ok"]:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
