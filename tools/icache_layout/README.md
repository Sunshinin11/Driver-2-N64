# icache_layout — ordem do código para o cache de instruções do VR4300

O cache de instruções do VR4300 tem 16 KB, mapeamento direto e linhas de 32 bytes: duas funções cujos endereços diferem de um
múltiplo de 16 KB disputam as mesmas linhas. Estas ferramentas pegam um traço exato de execução do **ares-64** (`cpuTraceStart`),
simulam o cache para qualquer ordem das seções `.text` e procuram a ordem com menos recargas. O resultado vira o `hot.ld`
(`--section-ordering-file`). O simulador reproduz a contagem de recargas do próprio traço com erro de ~0,03%.

No modo `full`, **toda** função executada no traço entra na lista, em ordem fixa. Assim, mudar código que não roda no quadro
não desloca o código do quadro, e a ordem continua valendo.

## Passos (a partir da raiz do repositório)

1. Compile a ROM de medição com o `hot.ld` atual e guarde `build_d2/d2_n64.map` (ex.: `a.map`).
2. Traço de 1 s: `ares-test tools/icache_layout/trace.js d2_n64.z64 a.trace 1.0 "[cam] cc=180 "`.
3. Ligue de novo sem lista (`HOT_LD=none.ld`) e guarde o `.map` (ex.: `d.map`): é a ordem natural do linker, para onde vai cada
   função que não está na lista.
4. `python3 tools/icache_layout/mapsec.py a.map a.json` e `python3 tools/icache_layout/mapsec.py d.map d.json`
   (na raiz do repositório: o alinhamento de cada seção vem dos objetos em `build_d2/o`).
5. `python3 tools/icache_layout/prep.py d.json a.json hot.ld a.trace ic`
6. `cc -O3 -o icsim tools/icache_layout/icsim.c -lm && ./icsim ic opt 1500 11 full`
7. `python3 tools/icache_layout/mkld.py ic ic.best tools/icache_layout/data_sections.ld > hot.ld`, compile e meça de novo.
   `data_sections.ld` guarda as posições fixas de dados (âncoras de 8 KB do cache de dados e variáveis colocadas longe da pilha),
   escolhidas com o histórico de recargas por endereço do ares-64 (`dcacheHistStart`/`dcacheHistWrite`).

---

# icache_layout — code order for the VR4300 instruction cache

The VR4300 instruction cache is 16 KB, direct-mapped, with 32-byte lines: two functions whose addresses differ by a multiple of
16 KB fight for the same lines. These tools take an exact **ares-64** execution trace (`cpuTraceStart`), simulate the cache for any
order of the `.text` sections and search for the order with the fewest refills. The result becomes `hot.ld`
(`--section-ordering-file`). The simulator reproduces the trace's own refill count within ~0.03%.

In `full` mode **every** function executed in the trace goes into the list, in a fixed order, so changing code that does not run
during the frame does not move the frame's code and the order stays valid. The steps are the same as above; `data_sections.ld`
holds the fixed data placements (8 KB data-cache anchors and variables moved away from the stack), chosen from the ares-64
per-address refill history.
