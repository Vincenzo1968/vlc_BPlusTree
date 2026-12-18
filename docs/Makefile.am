TEX_IT = \
    manuale_vlc_btree_it.tex \
    it/cap00_git.tex it/cap01_pager.tex it/cap02_leaf.tex it/cap03_split.tex it/cap04_delete.tex \
    it/cap05_cursors.tex it/cap06_gtk4_viewer.tex it/cap07_gtk4_grid.tex it/cap08_lru_cache.tex it/cap09_windows.tex it/cap10_varlen.tex it/cap11_examples.tex it/cap10_varlen.tex it/cap11_examples.tex

TEX_EN = \
    manuale_vlc_btree_en.tex \
    en/cap00_git.tex en/cap01_pager.tex en/cap02_leaf.tex en/cap03_split.tex en/cap04_delete.tex \
    en/cap05_cursors.tex en/cap06_gtk4_viewer.tex en/cap07_gtk4_grid.tex en/cap08_lru_cache.tex en/cap09_windows.tex en/cap10_varlen.tex en/cap11_examples.tex en/cap10_varlen.tex en/cap11_examples.tex

EXTRA_DIST = $(TEX_IT) $(TEX_EN)

if HAVE_PDFLATEX
doc_DATA = manuale_vlc_btree_it.pdf manuale_vlc_btree_en.pdf

manuale_vlc_btree_it.pdf: $(TEX_IT)
	TEXINPUTS="$(abs_srcdir):" pdflatex -interaction=nonstopmode -halt-on-error $(srcdir)/manuale_vlc_btree_it.tex
	TEXINPUTS="$(abs_srcdir):" pdflatex -interaction=nonstopmode -halt-on-error $(srcdir)/manuale_vlc_btree_it.tex

manuale_vlc_btree_en.pdf: $(TEX_EN)
	TEXINPUTS="$(abs_srcdir):" pdflatex -interaction=nonstopmode -halt-on-error $(srcdir)/manuale_vlc_btree_en.tex
	TEXINPUTS="$(abs_srcdir):" pdflatex -interaction=nonstopmode -halt-on-error $(srcdir)/manuale_vlc_btree_en.tex

CLEANFILES = *.aux *.log *.out *.toc manuale_vlc_btree_it.pdf manuale_vlc_btree_en.pdf
endif
