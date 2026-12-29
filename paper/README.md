# Paper sources

This directory contains the ICPP 2026 paper sources for BP-MDS.

- Main file: [`bp_mds.tex`](bp_mds.tex)
- Bibliography: [`references.bib`](references.bib)
- Figures: [`assets/`](assets/) and [`sections/results/`](sections/results/)
- Published version: [https://doi.org/10.1145/3832810.3832887](https://doi.org/10.1145/3832810.3832887)

`Makefile` in this directory is the upstream ACM `acmart` package makefile. It is not the BP-MDS solver build. Build the solver from the repository root with `make`.

The ACM class files are vendored so the paper can be rebuilt offline. They keep their original ACM / public-domain notices.
