if HAVE_PDFLATEX
doc_DATA = manuale_vlc_btree.pdf

TEX_FILES = \
    manuale_vlc_btree.tex \
    cap00_git.tex \
    cap01_pager.tex \
    cap02_leaf.tex \
    cap03_split.tex \
    cap04_delete.tex \
    cap05_cursors.tex \
    cap06_gtk4_viewer.tex \
    cap07_gtk4_grid.tex \
    cap08_lru_cache.tex

manuale_vlc_btree.pdf: $(TEX_FILES)
	pdflatex -interaction=nonstopmode -halt-on-error $(srcdir)/manuale_vlc_btree.tex
	pdflatex -interaction=nonstopmode -halt-on-error $(srcdir)/manuale_vlc_btree.tex

CLEANFILES = *.aux *.log *.out *.toc manuale_vlc_btree.pdf
endif
