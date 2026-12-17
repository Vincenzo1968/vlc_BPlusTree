# libvlcbtree

Motore **B+Tree** su disco in linguaggio C puro (C11), thread-safe, paginato a blocchi fissi da 4096 byte, con supporto multipiattaforma (Linux `.so`/`.a` e Windows `.dll`/`.lib` tramite GNU Autotools/Libtool) e manuale completo in LaTeX/PDF.

## Autore e Licenza
* **Autore:** Vincenzo Lo Cicero (`vincenzolocicero68@gmail.com`)
* **Licenza:** GNU GPLv3 o successiva

## Compilazione
```bash
autoreconf -fi
./configure
make -j4
```
