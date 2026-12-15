// ares-64 (ares-test): traco exato de 1 s de execucao a partir de uma marca no log da ROM
// uso: ares-test trace.js ROM SAIDA.trace SEGUNDOS "MARCA DO LOG"
const [rom, out, secs, marker] = ares.args;
ares.setHomebrew(true); ares.setRenderer("none"); ares.setRecompiler(false); ares.loadRom(rom); ares.resume();
if (marker && !ares.waitLog(marker, 900)) throw new Error("marca nao apareceu: " + marker);
ares.cpuTraceStart(out, {maxBytes: 2 ** 31}); ares.wait(Number(secs || 1)); console.log(JSON.stringify(ares.cpuTraceStop()));
