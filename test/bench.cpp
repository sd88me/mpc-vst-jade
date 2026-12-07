// Paced-free CPU bench: boot, then hold N notes of a patch and time renderSample().
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "baseLib/filesystem.h"
#include "jadeLib/jade.h"
#include "jadeLib/rom.h"
#include "jadeLib/jadePresetDecoder.h"
using namespace jadeLib;
using Clock = std::chrono::steady_clock;
int main(int argc, char** argv)
{
	if (argc < 2) return 2;
	Rom rom{std::string(argv[1])};
	if (!rom.isValid()) { puts("bad rom"); return 1; }
	std::array<std::vector<uint8_t>, 3> chips;
	for (int i = 0; i < 3 && argc > 2 + i; ++i) baseLib::filesystem::readFile(chips[i], argv[2 + i]);
	WaveRom waves(chips);
	std::vector<uint8_t> pcm = waves.isValid() ? waves.getData() : std::vector<uint8_t>(WaveRom::Size, 0);
	printf("waves: %s\n", waves.isValid() ? "real" : "zero");
	auto t = Clock::now();
	Jade j(rom.getData(), pcm);
	printf("boot %.1f s\n", std::chrono::duration<double>(Clock::now() - t).count());
	auto run = [&](const char* what, double secs)
	{
		const int n = int(secs * 44100);
		double peak = 0, worst = 0;
		const auto t0 = Clock::now();
		for (int b = 0; b < n / 128; ++b)
		{
			const auto tb = Clock::now();
			for (int i = 0; i < 128; ++i) { auto s = j.renderSample(); peak = std::max(peak, std::abs(s.first / 131072.0)); }
			worst = std::max(worst, std::chrono::duration<double>(Clock::now() - tb).count() / (128 / 44100.0));
		}
		const double w = std::chrono::duration<double>(Clock::now() - t0).count();
		printf("%-10s %5.1f%% of a core (worst block %.0f%%) peak %.3f\n", what, 100 * w / secs, 100 * worst, peak);
	};
	run("idle", 5);
	for (int p = 0; p < 6; ++p)
	{
		const int bank = p / 3 + 1, idx = (p % 3) * 20;
		const auto dump = decodePresetPatch(rom.getData(), PresetBank(bank), idx);
		synthLib::SMidiEvent e(synthLib::MidiEventSource::Host); e.sysex = dump; j.addMidiEvent(e);
		run("load", 1);
		for (int v = 0; v < 12; ++v) j.addMidiEvent(synthLib::SMidiEvent(synthLib::MidiEventSource::Host, 0x90, 40 + v * 3, 100));
		char name[32]; snprintf(name, sizeof name, "b%d p%d", bank, idx);
		run(name, 5);
		for (int v = 0; v < 12; ++v) j.addMidiEvent(synthLib::SMidiEvent(synthLib::MidiEventSource::Host, 0x80, 40 + v * 3, 0));
		run("tail", 1);
	}
}
