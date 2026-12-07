#include "jade_engine.h"

#include "fast_cores.h"
#include "jade_patch_table.h"

#include "jadeLib/jade.h"
#include "jadeLib/jadePresetDecoder.h"
#include "jadeLib/jadeSysex.h"
#include "jadeLib/jadetypes.h"
#include "jadeLib/jdImport.h"
#include "jadeLib/rom.h"
#include "jadeLib/romloader.h"
#include "jadeLib/srjvCard.h"
#include "synthLib/midiToSysex.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <map>
#include <mutex>
#include <pthread.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace jade
{
namespace
{
	using jadeLib::sysex::PatchSize;
	using PatchData = std::array<uint8_t, PatchSize>;
	using Dump = synthLib::SysexBuffer;

	constexpr uint32_t CommonSize = 0x76, ToneSize = 0x5C;
	constexpr int BankTiles = 22, PatchTiles = 28, WaveTiles = 24, MaxBanks = 64;

	// Output ring: frames, a power of two. One producer (the emulator thread), one consumer (render), no lock. The producer
	// keeps `target` frames ready (the fill level is latency); the target follows the host's block size.
	constexpr uint32_t RingSize = 4096, RingMask = RingSize - 1;
	constexpr int TargetMin = 448, TargetMargin = 256, TargetMax = 2048;
	constexpr int Chunk = 64, Fade = 256;
	// A patch load makes the effect DSPs recompile, several blocks' worth of work at once (480 % of a block on a Live III):
	// the emulator first runs this far ahead, then sends it, and stays ahead for LoadHold frames.
	constexpr int LoadTarget = 2600, LoadHold = 17640;

	// ---- files ------------------------------------------------------------------------------------------------------------
	bool readFile(const std::string& _path, std::vector<uint8_t>& _out, size_t _max = 16u << 20)
	{
		FILE* f = std::fopen(_path.c_str(), "rb");
		if (!f)
			return false;
		std::fseek(f, 0, SEEK_END);
		const long n = std::ftell(f);
		std::fseek(f, 0, SEEK_SET);
		bool ok = n > 0 && static_cast<size_t>(n) <= _max;
		if (ok)
		{
			_out.resize(static_cast<size_t>(n));
			ok = std::fread(_out.data(), 1, _out.size(), f) == _out.size();
		}
		std::fclose(f);
		return ok;
	}

	struct FileEntry { std::string name, path; size_t size; };

	// The files of a folder, sorted by name; macOS / Windows side files are skipped.
	std::vector<FileEntry> listFiles(const std::string& _dir)
	{
		std::vector<FileEntry> out;
		DIR* d = opendir(_dir.c_str());
		if (!d)
			return out;
		while (const dirent* e = readdir(d))
		{
			const std::string n = e->d_name;
			if (n.empty() || n[0] == '.' || n.find(':') != std::string::npos)
				continue;
			const std::string p = _dir + "/" + n;
			struct stat st;
			if (stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode))
				out.push_back({n, p, static_cast<size_t>(st.st_size)});
		}
		closedir(d);
		std::sort(out.begin(), out.end(), [](const FileEntry& a, const FileEntry& b) { return a.name < b.name; });
		return out;
	}

	std::string lower(std::string s)
	{
		for (auto& c : s)
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		return s;
	}

	std::string trimmed(const uint8_t* _p, size_t _n)
	{
		std::string s;
		for (size_t i = 0; i < _n; ++i)
			s.push_back(_p[i] >= 0x20 && _p[i] < 0x7f ? static_cast<char>(_p[i]) : ' ');
		while (!s.empty() && s.back() == ' ')
			s.pop_back();
		return s;
	}

	// A card's bank name from its file name ("SR-JV80-04 Vintage Synth - CS 0x....BIN" -> "Vintage Synth", "SO-PCM1-05.bin"
	// -> "PCM1-05"): the name inside the image is a code ("SYN100"). _inside is used for files named otherwise.
	std::string cardBankName(const std::string& _file, const std::string& _inside)
	{
		std::string s = _file.substr(0, _file.find_last_of('.'));
		const std::string n = lower(s);
		if (n.rfind("sr-jv80-", 0) == 0 && s.size() > 11 && s[10] == ' ')
		{
			s = s.substr(11, s.find(" - CS ") == std::string::npos ? std::string::npos : s.find(" - CS ") - 11);
			if (const size_t at = s.find(" of the 60s and 70s"); at != std::string::npos)
				s.replace(at, std::string::npos, " 60s & 70s");
			return s;
		}
		if (n.rfind("so-", 0) == 0)
			return s.substr(3);
		return _inside.empty() ? s : _inside;
	}

	// ---- a patch parameter by name ----------------------------------------------------------------------------------------
	const PatchParam* findParam(const char* _name)
	{
		static const std::map<std::string, const PatchParam*>& m = *[]
		{
			auto* r = new std::map<std::string, const PatchParam*>;   // never freed: no exit handler in an unloadable .so
			for (const auto& p : g_patchParams)
				(*r)[p.name] = &p;
			return r;
		}();
		const auto it = m.find(_name);
		return it == m.end() ? nullptr : it->second;
	}

	int readParam(const PatchData& _d, const PatchParam& _p)
	{
		return _p.bytes == 2 ? (_d[_p.off] << 7 | _d[_p.off + 1]) : _d[_p.off];
	}

	// ---- banks ------------------------------------------------------------------------------------------------------------
	enum class BankKind : uint8_t { Rom, Card, User };

	struct Bank
	{
		std::string name;
		BankKind kind = BankKind::Rom;
		int rom = 0;              // Rom: jadeLib::PresetBank
		std::string card;         // the expansion file the bank needs fitted (Card, or a JD-800 library's User bank)
		bool jv80 = false;        // Card: the board's JV-80 bank beside its native JD-990 one
		std::vector<std::string> names;
		std::vector<Dump> dumps;  // User
	};

	struct Card
	{
		jadeLib::ExpansionFile file;
		std::vector<std::string> waves;
	};

	struct Event { uint64_t at; synthLib::SMidiEvent ev; };
}

struct Engine::Impl
{
	std::string dataDir;

	// ---- loaded once by the emulator thread, read-only afterwards (published by `ready`) ----
	jadeLib::Rom rom;
	jadeLib::WaveRom waveRom;
	std::vector<uint8_t> pcm;      // the three wave chips, as the board takes them
	std::vector<std::string> intWaves;
	std::vector<Card> cards;
	std::vector<Bank> banks;
	std::vector<int> bankStart;
	int totalPatches = 0;
	std::atomic<bool> ready{false};
	std::atomic<bool> failed{false};
	std::string error;

	// ---- shared with the emulator thread, under mu ----
	std::mutex mu;
	PatchData patch{};
	std::array<bool, PatchSize> dirty{};
	bool anyDirty = false;
	bool sendAll = false;          // the whole patch goes to the board (a load)
	std::string wantExp, wantPcm;  // card file names the board should have fitted
	std::vector<Event> events;
	std::string pendingState;      // given before the banks were there

	// ---- front end side (one caller at a time) ----
	int bank = 1, index = 0;       // Preset A, first patch
	int browseBank = 1, browsePage = 0, bankPage = 0;
	std::array<int, 4> wavePage{{-1, -1, -1, -1}};
	std::atomic<int> octave{0};    // midi() reads it on the audio thread
	std::array<int8_t, 128> heldAs{};   // the note each held key was sent as (octave may change meanwhile)
	uint32_t serial = 1;
	std::map<std::string, std::array<int, 4>> macroBase;
	std::string cardLoaded;                // the expansion image patches are decoded from (8 MB: keep the last one)
	jadeLib::ExpansionRom cardImage;

	// ---- audio ----
	std::vector<float> ring = std::vector<float>(RingSize * 2, 0.0f);
	std::atomic<uint64_t> ringRead{0}, ringWrite{0};
	std::atomic<int> target{TargetMin};
	std::atomic<bool> quiet{true};     // booting / refitting a card: silence is expected
	std::atomic<uint32_t> underruns{0};
	std::atomic<bool> quit{false};
	std::thread thread;

	std::unique_ptr<jadeLib::Jade> board;
	std::string fittedExp, fittedPcm;

	// ====================================================================================================================
	std::string romDir() const { return dataDir + "/roms"; }

	bool loadRoms()
	{
		std::vector<FileEntry> files = listFiles(romDir());
		const auto more = listFiles(romDir() + "/expansions");
		files.insert(files.end(), more.begin(), more.end());

		std::array<std::vector<uint8_t>, 3> chips;
		bool wrongFirmware = false;
		for (const auto& f : files)
		{
			std::vector<uint8_t> data;
			if (f.size == jadeLib::Rom::Size && !rom.isValid())
			{
				if (!readFile(f.path, data))
					continue;
				jadeLib::Rom r(std::move(data), f.name);
				if (r.isValid())
					rom = std::move(r);
				else
					wrongFirmware = true;
			}
			else if (f.size == jadeLib::WaveRom::ChipSize)
			{
				if (!readFile(f.path, data))
					continue;
				const int c = jadeLib::WaveRom::chipIndex(data);
				if (c >= 0)
				{
					chips[static_cast<size_t>(c)] = std::move(data);
					continue;
				}
			}
			// an expansion: by file name, as upstream
			const std::string n = lower(f.name);
			const auto has = [&n](const char* s) { return n.find(s) != std::string::npos; };
			if (f.size < jadeLib::ExpansionRom::BankSize || f.size > jadeLib::ExpansionRom::SrJvMax)
				continue;
			jadeLib::ExpansionFile e;
			if (has("sr-jv") || has("srjv"))
				e.kind = jadeLib::ExpansionRom::Kind::SrJv;
			else if (has("pcm-card") || has("pcmcard") || has("pcm_card") || has("so-pcm") || has("sopcm") || has("so-jd80") || has("sojd80"))
				e.kind = jadeLib::ExpansionRom::Kind::PcmCard;
			else
				continue;
			e.path = f.path;
			e.name = f.name;
			cards.push_back({e, {}});
		}
		// bank order: the SR-JV80 boards, then the PCM cards
		std::stable_sort(cards.begin(), cards.end(), [](const Card& a, const Card& b)
			{ return a.file.kind == jadeLib::ExpansionRom::Kind::SrJv && b.file.kind != jadeLib::ExpansionRom::Kind::SrJv; });
		if (!rom.isValid())
		{
			error = wrongFirmware ? "Need JD-990 OS 1.05" : "No JD-990 firmware";
			return false;
		}
		waveRom = jadeLib::WaveRom(chips);
		if (!waveRom.isValid())
		{
#ifdef JADE_TEST
			if (std::getenv("JADE_SILENT_WAVES"))   // offline tests without the wave chips: everything runs, silently
			{
				pcm.assign(3 * jadeLib::WaveRom::ChipSize, 0);
				return true;
			}
#endif
			const char* missing = chips[0].empty() ? "A" : chips[1].empty() ? "B" : "C";
			error = std::string("No wave ROM ") + missing;
			return false;
		}
		intWaves = jadeLib::RomLoader::readWaveNames(waveRom);
		pcm.assign(waveRom.getData().begin(), waveRom.getData().end());
		return true;
	}

	void addRomBanks()
	{
		const char* names[3] = {"Internal", "Preset A", "Preset B"};
		for (int b = 0; b < 3; ++b)
		{
			Bank bk;
			bk.name = names[b];
			bk.rom = b;
			for (uint32_t i = 0; i < jadeLib::PresetPatchesPerBank; ++i)
				bk.names.push_back(jadeLib::sysex::patchName(jadeLib::decodePresetPatch(rom.getData(), static_cast<jadeLib::PresetBank>(b), i)));
			banks.push_back(std::move(bk));
		}
	}

	// Patch names of the expansions, cached in the data folder: a board is up to 8 MB to read and de-scramble.
	//   per card: "C <size> <file name>", "N <bank name>", then "P <patch>" lines; "J <bank name>" starts the JV-80 bank.
	void addCardBanks()
	{
		const std::string cachePath = dataDir + "/jade-cards.cache";
		std::map<std::string, std::vector<std::string>> cache;
		{
			std::vector<uint8_t> d;
			if (readFile(cachePath, d))
			{
				std::string key, line;
				for (const uint8_t c : d)
				{
					if (c != '\n') { line.push_back(static_cast<char>(c)); continue; }
					if (line.rfind("C ", 0) == 0) { key = line.substr(2); cache[key]; }
					else if (!key.empty()) cache[key].push_back(line);
					line.clear();
				}
			}
		}
		std::string write;
		for (auto& c : cards)
		{
			struct stat st;
			if (stat(c.file.path.c_str(), &st) != 0)
				continue;
			const std::string key = std::to_string(static_cast<long long>(st.st_size)) + " " + c.file.name;
			c.waves = jadeLib::RomLoader::readWaveNames(c.file);
			auto it = cache.find(key);
			if (it == cache.end())
			{
				std::vector<std::string> lines;
				const auto exp = jadeLib::RomLoader::loadExpansion(c.file);
				if (exp.isValid())
				{
					const auto info = jadeLib::srjv::getCardInfo(exp.getData());
					const auto slot = c.file.kind == jadeLib::ExpansionRom::Kind::PcmCard ? jadeLib::srjv::CardSlot::PcmCard : jadeLib::srjv::CardSlot::Expansion;
					if (info.isValid())
					{
						lines.push_back("N " + info.name);
						for (uint32_t i = 0; i < info.patchCount(); ++i)
							lines.push_back("P " + jadeLib::sysex::patchName(jadeLib::srjv::decodePatch(exp.getData(), info, i, rom, slot)));
						if (info.hasSecondaryJv80Bank())
						{
							lines.push_back("J " + info.name);
							for (uint32_t i = 0; i < info.secondaryPatchCount(); ++i)
								lines.push_back("P " + jadeLib::sysex::patchName(jadeLib::srjv::decodePatchJv80(exp.getData(), info, i, rom, slot)));
						}
					}
				}
				it = cache.emplace(key, std::move(lines)).first;
			}
			write += "C " + key + "\n";
			for (const auto& line : it->second)
			{
				write += line + "\n";
				if (line.size() < 2)
					continue;
				const std::string v = line.substr(2);
				if (line[0] == 'N' || line[0] == 'J')
				{
					Bank bk;
					bk.kind = BankKind::Card;
					bk.card = c.file.name;
					bk.jv80 = line[0] == 'J';
					bk.name = cardBankName(c.file.name, v) + (bk.jv80 ? " (JV)" : "");
					banks.push_back(std::move(bk));
				}
				else if (line[0] == 'P' && !banks.empty() && banks.back().kind == BankKind::Card)
					banks.back().names.push_back(v);
			}
		}
		if (FILE* f = std::fopen((cachePath + ".tmp").c_str(), "wb"))
		{
			const bool ok = std::fwrite(write.data(), 1, write.size(), f) == write.size();
			std::fclose(f);
			if (ok)
				std::rename((cachePath + ".tmp").c_str(), cachePath.c_str());
		}
	}

	void addUserBanks()
	{
		for (const auto& f : listFiles(dataDir + "/banks"))
		{
			std::vector<uint8_t> d;
			if (!readFile(f.path, d, 4u << 20))
				continue;
			Bank bk;
			bk.kind = BankKind::User;
			const auto dot = f.name.find_last_of('.');
			bk.name = f.name.substr(0, dot);
			for (auto& dump : jadeLib::jdImport::importPatches(Dump(d.begin(), d.end())))
			{
				if (jadeLib::sysex::isPerformanceDump(dump) || jadeLib::sysex::isRhythmDump(dump))
					continue;
				auto temp = jadeLib::sysex::reAddressToTemp(dump);
				bk.names.push_back(jadeLib::sysex::patchName(temp));
				bk.dumps.push_back(std::move(temp));
			}
			// Roland's JD-800 sound library: the patches of SL-JD80-nn play the waves of the SO-JD80-nn card
			const std::string n = lower(f.name);
			if (const size_t at = n.find("sl-jd80-"); at != std::string::npos && n.size() >= at + 10)
				for (const auto& c : cards)
					if (lower(c.file.name).find("so-jd80-" + n.substr(at + 8, 2)) != std::string::npos)
						bk.card = c.file.name;
			if (!bk.names.empty())
				banks.push_back(std::move(bk));
		}
	}

	void indexBanks()
	{
		banks.erase(std::remove_if(banks.begin(), banks.end(), [](const Bank& b) { return b.names.empty(); }), banks.end());
		if (banks.size() > MaxBanks)
			banks.resize(MaxBanks);
		totalPatches = 0;
		bankStart.clear();
		for (const auto& b : banks)
		{
			bankStart.push_back(totalPatches);
			totalPatches += static_cast<int>(b.names.size());
		}
	}

	const Card* findCard(const std::string& _name) const
	{
		for (const auto& c : cards)
			if (c.file.name == _name)
				return &c;
		return nullptr;
	}

	// ---- patches ----------------------------------------------------------------------------------------------------------
	bool fetchPatch(const Bank& _b, int _i, PatchData& _out)
	{
		Dump dump;
		if (_b.kind == BankKind::Rom)
			dump = jadeLib::decodePresetPatch(rom.getData(), static_cast<jadeLib::PresetBank>(_b.rom), static_cast<uint32_t>(_i));
		else if (_b.kind == BankKind::User)
			dump = _b.dumps[static_cast<size_t>(_i)];
		else if (const Card* c = findCard(_b.card))
		{
			if (cardLoaded != c->file.name)
			{
				cardImage = jadeLib::RomLoader::loadExpansion(c->file);
				cardLoaded = c->file.name;
			}
			const auto& exp = cardImage;
			if (!exp.isValid())
				return false;
			const auto info = jadeLib::srjv::getCardInfo(exp.getData());
			const auto slot = c->file.kind == jadeLib::ExpansionRom::Kind::PcmCard ? jadeLib::srjv::CardSlot::PcmCard : jadeLib::srjv::CardSlot::Expansion;
			dump = _b.jv80 ? jadeLib::srjv::decodePatchJv80(exp.getData(), info, static_cast<uint32_t>(_i), rom, slot)
			               : jadeLib::srjv::decodePatch(exp.getData(), info, static_cast<uint32_t>(_i), rom, slot);
		}
		return !dump.empty() && jadeLib::sysex::extractTempPatch(dump, _out.data());
	}

	void loadPatch(int _bank, int _i)
	{
		if (!ready.load() || banks.empty())
			return;
		_bank = std::clamp(_bank, 0, static_cast<int>(banks.size()) - 1);
		const Bank& b = banks[static_cast<size_t>(_bank)];
		_i = std::clamp(_i, 0, static_cast<int>(b.names.size()) - 1);
		PatchData d;
		if (!fetchPatch(b, _i, d))
			return;
		bank = _bank;
		index = _i;
		browseBank = _bank;
		browsePage = _i / PatchTiles;
		bankPage = _bank / BankTiles;
		std::lock_guard<std::mutex> g(mu);
		patch = d;
		if (!b.card.empty())
		{
			if (const Card* c = findCard(b.card))
				(c->file.kind == jadeLib::ExpansionRom::Kind::PcmCard ? wantPcm : wantExp) = b.card;
		}
		patchReplaced();
	}

	void patchReplaced()   // mu held
	{
		sendAll = true;
		anyDirty = false;
		dirty.fill(false);
		macroBase.clear();
		wavePage.fill(-1);
		++serial;
	}

	int globalIndex() const { return banks.empty() ? 0 : bankStart[static_cast<size_t>(bank)] + index; }

	void selectGlobal(int _n)
	{
		if (!ready.load() || banks.empty())
			return;
		_n = std::clamp(_n, 0, totalPatches - 1);
		int b = static_cast<int>(banks.size()) - 1;
		while (b > 0 && _n < bankStart[static_cast<size_t>(b)])
			--b;
		loadPatch(b, _n - bankStart[static_cast<size_t>(b)]);
	}

	void step(int _delta)   // PATCH -/+: on BANKS it starts in the bank being browsed
	{
		if (!ready.load() || banks.empty())
			return;
		if (browseBank != bank)
		{
			loadPatch(browseBank, _delta > 0 ? 0 : static_cast<int>(banks[static_cast<size_t>(browseBank)].names.size()) - 1);
			return;
		}
		selectGlobal(globalIndex() + _delta);
	}

	// ---- parameter edits --------------------------------------------------------------------------------------------------
	void writeByte(uint32_t _off, uint8_t _v)   // mu held
	{
		if (patch[_off] == _v)
			return;
		patch[_off] = _v;
		dirty[_off] = true;
		anyDirty = true;
	}

	void writeParam(const PatchParam& _p, int _v)
	{
		_v = std::clamp(_v, static_cast<int>(_p.min), static_cast<int>(_p.max));
		std::lock_guard<std::mutex> g(mu);
		if (readParam(patch, _p) == _v)
			return;
		if (_p.bytes == 2)
		{
			writeByte(_p.off, static_cast<uint8_t>(_v >> 7));
			writeByte(_p.off + 1u, static_cast<uint8_t>(_v & 0x7f));
			dirty[_p.off] = dirty[_p.off + 1] = true;   // a pair always travels whole
		}
		else
			writeByte(_p.off, static_cast<uint8_t>(_v));
	}

	// The PLAY page macros move one control of all four tones together, keeping the differences between them.
	struct Macro { const char* key; const char* suffix; int bias; };
	static const Macro* macro(const char* _key)
	{
		static const Macro m[] = {
			{"macro_cutoff", "TvfCutoff", 0}, {"macro_resonance", "TvfResonance", 0}, {"macro_tvf_env_depth", "TvfEnvDepth", 50},
			{"macro_lfo_depth", "Lfo1DepthTvf", 50}, {"macro_attack", "TvaEnvTime1", 0}, {"macro_decay", "TvaEnvTime3", 0},
			{"macro_sustain", "TvaEnvSustain", 0}, {"macro_release", "TvaEnvTime4", 0}, {"macro_f_attack", "TvfEnvTime1", 0},
			{"macro_f_decay", "TvfEnvTime3", 0}, {"macro_f_sustain", "TvfEnvSustain", 0}, {"macro_f_release", "TvfEnvTime4", 0}};
		for (const auto& e : m)
			if (!std::strcmp(e.key, _key))
				return &e;
		return nullptr;
	}

	static const PatchParam* toneParam(int _t, const char* _suffix)
	{
		char n[64];
		std::snprintf(n, sizeof n, "Tone%c%s", 'A' + _t, _suffix);
		return findParam(n);
	}

	std::array<int, 4> toneValues(const char* _suffix)
	{
		std::array<int, 4> v{};
		std::lock_guard<std::mutex> g(mu);
		for (int t = 0; t < 4; ++t)
			if (const auto* p = toneParam(t, _suffix))
				v[static_cast<size_t>(t)] = readParam(patch, *p);
		return v;
	}

	int toneMask() const
	{
		const auto* p = findParam("PatchLayerTone");
		return p ? patch[p->off] : 1;
	}

	int mean(const std::array<int, 4>& _v)
	{
		const int mask = toneMask() ? toneMask() : 15;
		int sum = 0, n = 0;
		for (int t = 0; t < 4; ++t)
			if (mask & 1 << t) { sum += _v[static_cast<size_t>(t)]; ++n; }
		return static_cast<int>(std::lround(static_cast<double>(sum) / std::max(1, n)));
	}

	void setMacro(const Macro& _m, int _v)
	{
		_v += _m.bias;
		auto it = macroBase.find(_m.key);
		if (it == macroBase.end())
			it = macroBase.emplace(_m.key, toneValues(_m.suffix)).first;
		const int delta = _v - mean(it->second);
		for (int t = 0; t < 4; ++t)
			if (const auto* p = toneParam(t, _m.suffix))
				writeParam(*p, it->second[static_cast<size_t>(t)] + delta);
	}

	// ---- waves ------------------------------------------------------------------------------------------------------------
	const std::vector<std::string>& waveList(int _t)
	{
		static const std::vector<std::string>& none = *new std::vector<std::string>;
		const auto* p = toneParam(_t, "WaveSource");
		int src;
		std::string card;
		{
			std::lock_guard<std::mutex> g(mu);
			src = p ? patch[p->off] : 0;
			card = src == 1 ? wantPcm : wantExp;
		}
		if (src == 0)
			return intWaves;
		const Card* c = findCard(card);
		return c ? c->waves : none;
	}

	int waveNumber(int _t)
	{
		char n[16];
		std::snprintf(n, sizeof n, "Tone%cWave", 'A' + _t);
		const auto* p = findParam(n);
		std::lock_guard<std::mutex> g(mu);
		return p ? readParam(patch, *p) : 0;
	}

	void setWave(int _t, int _w)
	{
		const auto& list = waveList(_t);
		if (!list.empty())
			_w = std::clamp(_w, 0, static_cast<int>(list.size()) - 1);
		char n[16];
		std::snprintf(n, sizeof n, "Tone%cWave", 'A' + _t);
		if (const auto* p = findParam(n))
			writeParam(*p, _w);
		wavePage[static_cast<size_t>(_t)] = -1;   // the page follows the wave again
	}

	int wavePageOf(int _t)
	{
		const int pages = std::max(1, (static_cast<int>(waveList(_t).size()) + WaveTiles - 1) / WaveTiles);
		const int p = wavePage[static_cast<size_t>(_t)];
		return std::clamp(p < 0 ? waveNumber(_t) / WaveTiles : p, 0, pages - 1);
	}

	// ---- state ------------------------------------------------------------------------------------------------------------
	std::string state()
	{
		std::lock_guard<std::mutex> g(mu);
		if (!pendingState.empty())
			return pendingState;
		if (!ready.load() || banks.empty())
			return {};
		std::string hex;
		hex.reserve(PatchSize * 2);
		for (const uint8_t b : patch)
		{
			hex.push_back("0123456789abcdef"[b >> 4]);
			hex.push_back("0123456789abcdef"[b & 15]);
		}
		const auto esc = [](const std::string& s)
		{
			std::string r;
			for (const char c : s)
				if (c != '"' && c != '\\' && static_cast<unsigned char>(c) >= 0x20)
					r.push_back(c);
			return r;
		};
		return "{\"jade\":1,\"bank\":\"" + esc(banks[static_cast<size_t>(bank)].name) + "\",\"index\":" + std::to_string(index)
			+ ",\"octave\":" + std::to_string(octave.load()) + ",\"exp\":\"" + esc(wantExp) + "\",\"pcm\":\"" + esc(wantPcm)
			+ "\",\"data\":\"" + hex + "\"}";
	}

	static std::string field(const std::string& _s, const char* _key)
	{
		const std::string k = std::string("\"") + _key + "\":";
		size_t p = _s.find(k);
		if (p == std::string::npos)
			return {};
		p += k.size();
		if (p < _s.size() && _s[p] == '"')
		{
			const size_t e = _s.find('"', p + 1);
			return e == std::string::npos ? std::string() : _s.substr(p + 1, e - p - 1);
		}
		const size_t e = _s.find_first_of(",}", p);
		return _s.substr(p, e == std::string::npos ? std::string::npos : e - p);
	}

	void applyState(const std::string& _s)
	{
		std::lock_guard<std::mutex> g(mu);
		if (!ready.load())
			pendingState = _s;
		else
			restore(_s);
	}

	bool restore(const std::string& _s)   // mu held
	{
		if (field(_s, "jade") != "1")
			return false;
		const std::string hex = field(_s, "data");
		if (hex.size() != PatchSize * 2 || banks.empty())
			return false;
		PatchData d;
		for (size_t i = 0; i < PatchSize; ++i)
		{
			const auto nib = [](char c) { return c >= 'a' ? c - 'a' + 10 : c - '0'; };
			d[i] = static_cast<uint8_t>((nib(hex[i * 2]) << 4 | nib(hex[i * 2 + 1])) & 0x7f);
		}
		const std::string name = field(_s, "bank");
		for (size_t b = 0; b < banks.size(); ++b)
			if (banks[b].name == name)
				bank = static_cast<int>(b);
		bank = std::clamp(bank, 0, static_cast<int>(banks.size()) - 1);
		index = std::clamp(std::atoi(field(_s, "index").c_str()), 0, static_cast<int>(banks[static_cast<size_t>(bank)].names.size()) - 1);
		browseBank = bank;
		browsePage = index / PatchTiles;
		bankPage = bank / BankTiles;
		octave = std::clamp(std::atoi(field(_s, "octave").c_str()), -3, 3);
		patch = d;
		wantExp = field(_s, "exp");
		wantPcm = field(_s, "pcm");
		patchReplaced();
		return true;
	}

	// ---- the emulator thread ----------------------------------------------------------------------------------------------
	bool fitBoard(const std::string& _exp, const std::string& _pcm)
	{
		std::vector<jadeLib::ExpansionRom> exp;
		for (const auto* n : {&_exp, &_pcm})
			if (const Card* c = findCard(*n))
			{
				auto e = jadeLib::RomLoader::loadExpansion(c->file);
				if (e.isValid())
					exp.push_back(std::move(e));
			}
		board.reset();
		board = std::make_unique<jadeLib::Jade>(rom.getData(), pcm, exp);
		fittedExp = _exp;
		fittedPcm = _pcm;
		return board->isValid();
	}

	void sendDump(const Dump& _dump)
	{
		synthLib::SysexBufferList msgs;
		synthLib::MidiToSysex::splitMultipleSysex(msgs, _dump);
		for (auto& msg : msgs)
		{
			synthLib::SMidiEvent e(synthLib::MidiEventSource::Host);
			e.sysex = std::move(msg);
			board->addMidiEvent(e);
		}
	}

	void renderToRing(int _frames, float _from = 1.0f, float _to = 1.0f)
	{
		const uint64_t w = ringWrite.load(std::memory_order_relaxed);
		for (int i = 0; i < _frames; ++i)
		{
			const auto s = board->renderSample();
			const float g = (_from + (_to - _from) * (static_cast<float>(i + 1) / static_cast<float>(_frames))) / 131072.0f;
			const size_t p = ((w + static_cast<uint64_t>(i)) & RingMask) * 2;
			ring[p] = static_cast<float>(s.first) * g;
			ring[p + 1] = static_cast<float>(s.second) * g;
		}
		ringWrite.store(w + static_cast<uint64_t>(_frames), std::memory_order_release);
	}

	void run()
	{
		pthread_setname_np(pthread_self(), "jade-load");
		if (!loadRoms())
		{
			failed.store(true);
			std::fprintf(stderr, "Jade: %s (in %s)\n", error.c_str(), romDir().c_str());
			return;
		}
		addRomBanks();
		addCardBanks();
		addUserBanks();
		indexBanks();

		pthread_setname_np(pthread_self(), "jade-emu");
		fastcores::pin_this_thread();
		sched_param sp{};
		sp.sched_priority = fastcores::rt_priority(45);
		if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) != 0)
			std::fprintf(stderr, "Jade: no realtime priority, continuing\n");

		if (banks.empty())
		{
			error = "No patches found";
			failed.store(true);
			return;
		}
		{
			// every set / get returns early until `ready`, so the first patch (or the state given meanwhile) goes in alone
			std::lock_guard<std::mutex> g(mu);
			if (pendingState.empty() || !restore(pendingState))
			{
				bank = browseBank = std::min(1, static_cast<int>(banks.size()) - 1);
				PatchData d;
				if (fetchPatch(banks[static_cast<size_t>(bank)], 0, d))
				{
					patch = d;
					patchReplaced();
				}
			}
			pendingState.clear();
			ready.store(true);
		}

		std::string exp, pcm;
		{
			std::lock_guard<std::mutex> g(mu);
			exp = wantExp;
			pcm = wantPcm;
		}
		if (!fitBoard(exp, pcm))
		{
			error = "JD-990 did not boot";
			failed.store(true);
			return;
		}

		std::vector<Event> pendingEvents;
		uint32_t logged = 0;
		quiet.store(false);
		uint64_t boostUntil = 0;       // ring position up to which the emulator runs further ahead (a patch load)
		bool loadWaiting = false;
		while (!quit.load(std::memory_order_relaxed))
		{
			const uint64_t r = ringRead.load(std::memory_order_acquire), w = ringWrite.load(std::memory_order_relaxed);
			const int ahead = loadWaiting || w < boostUntil ? std::max(LoadTarget, target.load(std::memory_order_relaxed))
			                                                : target.load(std::memory_order_relaxed);
			if (static_cast<int>(w - r) >= ahead)
			{
				const uint32_t u = underruns.load(std::memory_order_relaxed);
				if (u != logged)
				{
					if (u <= 20 || u / 100 != logged / 100)
						std::fprintf(stderr, "Jade: audio underruns %u\n", u);
					logged = u;
				}
				usleep(700);
				continue;
			}

			PatchData all;
			bool load = false, refit = false;
			uint32_t runOff = 0, runLen = 0;
			uint8_t run[256];
			{
				std::unique_lock<std::mutex> g(mu, std::try_to_lock);
				if (g.owns_lock())
				{
					for (auto& e : events)
						pendingEvents.push_back(std::move(e));
					events.clear();
					refit = wantExp != fittedExp || wantPcm != fittedPcm;
					if (refit)
					{
						exp = wantExp;
						pcm = wantPcm;
						sendAll = true;
					}
					else if (sendAll && (!loadWaiting || static_cast<int>(w - r) < LoadTarget - Chunk))
						loadWaiting = true;   // run ahead first
					else if (sendAll)
					{
						loadWaiting = false;
						boostUntil = w + LoadHold;
						all = patch;
						load = true;
						sendAll = false;
						anyDirty = false;
						dirty.fill(false);
					}
					// edits: the next run of changed bytes, once the firmware has taken the last one in. Never across
					// the common / tone blocks.
					else if (anyDirty && board->firmwareDigested())
					{
						uint32_t i = 0;
						while (i < PatchSize && !dirty[i])
							++i;
						if (i == PatchSize)
							anyDirty = false;
						else
						{
							const uint32_t end = i < CommonSize ? CommonSize : CommonSize + ((i - CommonSize) / ToneSize + 1) * ToneSize;
							runOff = i;
							while (i < end && dirty[i] && runLen < sizeof run)
							{
								run[runLen++] = patch[i];
								dirty[i++] = false;
							}
						}
					}
				}
			}
			if (refit)
			{
				quiet.store(true);
				renderToRing(Fade, 1.0f, 0.0f);
				if (!fitBoard(exp, pcm))
				{
					error = "JD-990 did not boot";
					failed.store(true);
					return;
				}
				quiet.store(false);
				continue;
			}
			if (load)
			{
				std::vector<Dump> dumps;
				jadeLib::sysex::buildTempPatchDumps(all.data(), dumps);
				for (const auto& d : dumps)
					sendDump(d);
			}
			else if (runLen)
				sendDump(jadeLib::sysex::buildDT1(jadeLib::sysex::makeAddress(jadeLib::sysex::AreaTempPatch, 0,
					static_cast<uint8_t>(runOff >> 7), static_cast<uint8_t>(runOff & 0x7f)), run, runLen));

			// MIDI goes in at the sample it is due: a constant latency of `target` frames
			int n = Chunk;
			size_t k = 0;
			for (; k < pendingEvents.size() && pendingEvents[k].at <= w; ++k)
				board->addMidiEvent(pendingEvents[k].ev);
			pendingEvents.erase(pendingEvents.begin(), pendingEvents.begin() + static_cast<ptrdiff_t>(k));
			if (!pendingEvents.empty())
				n = static_cast<int>(std::min<uint64_t>(Chunk, pendingEvents.front().at - w));
			renderToRing(n);

			std::vector<synthLib::SMidiEvent> sink;
			board->readMidiOut(sink);
		}
	}
};

// ==========================================================================================================================
Engine::Engine(const std::string& _dataDir) : m(std::make_unique<Impl>())
{
	m->dataDir = _dataDir;
	m->heldAs.fill(-1);
	m->thread = std::thread([this] { m->run(); });
}

Engine::~Engine()
{
	m->quit.store(true);
	m->thread.join();
}

void Engine::midi(const uint8_t* _msg, int _len, int _sampleOffset)
{
	if (_len < 1 || !m->ready.load())
		return;
	uint8_t st = _msg[0], a = _len > 1 ? _msg[1] & 0x7f : 0, b = _len > 2 ? _msg[2] & 0x7f : 0;
	if (st < 0x80 || st >= 0xf0)
		return;
	const uint8_t type = st & 0xf0;
	if (type == 0xc0)   // program change: set("program") from the caller's worker, never decoded on the audio thread
		return;
	if (type == 0xb0 && (a == 0 || a == 32))   // bank select: the banks are the plugin's own
		return;
	if (type == 0x90 && b)
	{
		const int n = a + m->octave.load() * 12;
		if (n < 0 || n > 127)
			return;
		m->heldAs[a] = static_cast<int8_t>(n);
		a = static_cast<uint8_t>(n);
	}
	else if (type == 0x80 || type == 0x90 || type == 0xa0)
	{
		const int n = m->heldAs[a] >= 0 ? m->heldAs[a] : a;
		if (type != 0xa0)
			m->heldAs[a] = -1;
		a = static_cast<uint8_t>(n);
	}
	// every channel plays: onto the patch-mode receive channel (1)
	synthLib::SMidiEvent e(synthLib::MidiEventSource::Host, type, a, b);
	const uint64_t at = m->ringRead.load(std::memory_order_relaxed) + static_cast<uint64_t>(std::max(0, _sampleOffset))
		+ static_cast<uint64_t>(m->target.load(std::memory_order_relaxed));
	std::lock_guard<std::mutex> g(m->mu);
	if (m->events.size() < 1024)
		m->events.push_back({at, std::move(e)});
}

void Engine::render(float* _left, float* _right, int _frames)
{
	const uint64_t r = m->ringRead.load(std::memory_order_relaxed);
	uint64_t avail = m->ringWrite.load(std::memory_order_acquire) - r;
	const bool expected = m->quiet.load() || m->failed.load();
	// A host that renders faster than real time (bounce, export) drains the ring faster than the emulator fills it: give
	// the emulator a moment (bounded: 200 ms).
	if (avail < static_cast<uint64_t>(_frames) && !expected)
		for (int w = 0; w < 2000 && avail < static_cast<uint64_t>(_frames); ++w)
		{
			usleep(100);
			avail = m->ringWrite.load(std::memory_order_acquire) - r;
		}
	const int n = static_cast<int>(std::min<uint64_t>(avail, static_cast<uint64_t>(_frames)));
	for (int i = 0; i < n; ++i)
	{
		const size_t p = ((r + static_cast<uint64_t>(i)) & RingMask) * 2;
		_left[i] = m->ring[p];
		_right[i] = m->ring[p + 1];
	}
	for (int i = n; i < _frames; ++i)
		_left[i] = _right[i] = 0.0f;
	m->ringRead.store(r + static_cast<uint64_t>(n), std::memory_order_release);
	if (n < _frames && !expected)
		m->underruns.fetch_add(1, std::memory_order_relaxed);
}

std::string Engine::getState() { return m->state(); }

void Engine::set(const char* _key, const char* _value)
{
	Impl& e = *m;
	const std::string k = _key;
	const int v = std::atoi(_value);
	if (k == "host_block")
	{
		e.target.store(std::clamp(v + TargetMargin, TargetMin, TargetMax));
		return;
	}
	if (k == "state") { e.applyState(_value); return; }
	if (!e.ready.load())
		return;
	const int nb = static_cast<int>(e.banks.size());
	if (k == "program") { e.loadPatch(e.bank, v); return; }
	if (k == "preset") { e.selectGlobal(v); return; }
	if (k == "preset_step") { e.step(v); return; }
	if (k == "bank_select") { if (v != e.bank) e.loadPatch(v, 0); return; }
	if (k == "prev_bank") { e.loadPatch((e.bank + nb - 1) % nb, 0); return; }
	if (k == "next_bank") { e.loadPatch((e.bank + 1) % nb, 0); return; }
	if (k == "browse_bank_index")
	{
		if (v >= 0 && v < nb && v != e.browseBank)
		{
			e.browseBank = v;
			e.browsePage = 0;
			e.bankPage = v / BankTiles;
		}
		return;
	}
	const auto patchPages = [&] { return std::max(1, (static_cast<int>(e.banks[static_cast<size_t>(e.browseBank)].names.size()) + PatchTiles - 1) / PatchTiles); };
	if (k == "patch_page_index") { e.browsePage = std::clamp(v, 0, patchPages() - 1); return; }
	if (k == "patch_page_next") { e.browsePage = (e.browsePage + 1) % patchPages(); return; }
	if (k == "patch_page_prev") { e.browsePage = (e.browsePage + patchPages() - 1) % patchPages(); return; }
	const int bankPages = std::max(1, (nb + BankTiles - 1) / BankTiles);
	if (k == "bank_page_next") { e.bankPage = (e.bankPage + 1) % bankPages; return; }
	if (k == "bank_page_prev") { e.bankPage = (e.bankPage + bankPages - 1) % bankPages; return; }
	if (k.rfind("bank_slot_", 0) == 0)
	{
		const int s = e.bankPage * BankTiles + std::atoi(_key + 10) - 1;
		if (s >= 0 && s < nb)
		{
			e.browseBank = s;
			e.browsePage = 0;
		}
		return;
	}
	if (k.rfind("patch_slot_", 0) == 0)
	{
		const int i = e.browsePage * PatchTiles + std::atoi(_key + 11) - 1;
		if (i >= 0 && i < static_cast<int>(e.banks[static_cast<size_t>(e.browseBank)].names.size()))
		{
			const int page = e.bankPage;
			e.loadPatch(e.browseBank, i);
			e.bankPage = page;
		}
		return;
	}
	if (k == "octave_transpose") { e.octave = std::clamp(v, -3, 3); return; }
	if (k.rfind("tone_sw_", 0) == 0)
	{
		const int t = std::atoi(_key + 8);
		if (const auto* p = findParam("PatchLayerTone"))
		{
			int mask = e.toneMask();
			mask = v ? mask | 1 << t : mask & ~(1 << t);
			e.writeParam(*p, mask);
		}
		return;
	}
	if (const auto* mc = Impl::macro(_key)) { e.setMacro(*mc, v); return; }
	if (k.rfind("wavetile_", 0) == 0 && k.size() > 11)
	{
		const int t = _key[9] - '0';
		if (t >= 0 && t < 4)
		{
			const int w = e.wavePageOf(t) * WaveTiles + std::atoi(_key + 11) - 1;
			if (w < static_cast<int>(e.waveList(t).size()))
			{
				const int page = e.wavePageOf(t);
				e.setWave(t, w);
				e.wavePage[static_cast<size_t>(t)] = page;
			}
		}
		return;
	}
	if (k.rfind("wavepage_prev_", 0) == 0 || k.rfind("wavepage_next_", 0) == 0)
	{
		const int t = _key[14] - '0';
		if (t >= 0 && t < 4)
		{
			const int pages = std::max(1, (static_cast<int>(e.waveList(t).size()) + WaveTiles - 1) / WaveTiles);
			e.wavePage[static_cast<size_t>(t)] = (e.wavePageOf(t) + (_key[9] == 'n' ? 1 : pages - 1)) % pages;
		}
		return;
	}
	if (const auto* p = findParam(_key))
	{
		if (k.size() == 9 && k.compare(5, 4, "Wave") == 0)
		{
			e.setWave(k[4] - 'A', v);
			return;
		}
		// editing a tone value ends a macro gesture on it
		if (k.size() > 5 && k.compare(0, 4, "Tone") == 0)
			for (auto it = e.macroBase.begin(); it != e.macroBase.end();)
				it = k.compare(5, std::string::npos, Impl::macro(it->first.c_str())->suffix) == 0 ? e.macroBase.erase(it) : std::next(it);
		e.writeParam(*p, v);
	}
}

bool Engine::get(const char* _key, char* _out, int _size)
{
	Impl& e = *m;
	const std::string k = _key;
	const auto put = [&](const std::string& s) { std::snprintf(_out, static_cast<size_t>(_size), "%s", s.c_str()); return true; };
	const auto num = [&](long long v) { std::snprintf(_out, static_cast<size_t>(_size), "%lld", v); return true; };

	if (k == "state")
	{
		const auto s = e.state();
		return !s.empty() && put(s);
	}
	if (k == "loading_complete") return num(e.ready.load() ? 1 : 0);
	if (k == "underruns") return num(e.underruns.load());
	if (k == "error") return e.failed.load() && put(e.error);
	if (!e.ready.load() || e.banks.empty())
	{
		if (k == "patch_name") return put(e.failed.load() ? e.error : "Loading...");
		return false;
	}
	if (k == "patch_name")
	{
		if (e.failed.load())
			return put(e.error);
		std::lock_guard<std::mutex> g(e.mu);
		return put(trimmed(e.patch.data(), jadeLib::sysex::NameLength));
	}
	if (k == "patch_serial") return num(e.serial);
	if (k == "display_rev") return num(e.serial);
	if (k == "mode") return num(0);
	if (k == "performance") return num(0);
	if (k == "total_patches") return num(e.totalPatches);
	if (k == "preset") return num(e.globalIndex());
	if (k == "bank_name") return put(e.banks[static_cast<size_t>(e.bank)].name);
	if (k == "bank_select") return num(e.bank);
	if (k == "browse_bank_index") return num(e.browseBank);
	if (k == "patch_page_index") return num(e.browsePage);
	const Bank& br = e.banks[static_cast<size_t>(e.browseBank)];
	if (k == "patch_page_text")
		return put(br.name + "   " + std::to_string(e.browsePage + 1) + " / " + std::to_string(std::max(1, (static_cast<int>(br.names.size()) + PatchTiles - 1) / PatchTiles)));
	const int nb = static_cast<int>(e.banks.size());
	if (k == "bank_page_text")
		return put(std::to_string(e.bankPage + 1) + " / " + std::to_string(std::max(1, (nb + BankTiles - 1) / BankTiles)));
	const bool on = k.size() > 3 && k.compare(k.size() - 3, 3, "_on") == 0;
	if (k.rfind("bank_slot_", 0) == 0)
	{
		const int s = e.bankPage * BankTiles + std::atoi(_key + 10) - 1;
		if (on) return num(s == e.browseBank);
		return put(s < nb ? e.banks[static_cast<size_t>(s)].name : "");
	}
	if (k.rfind("patch_slot_", 0) == 0)
	{
		const int i = e.browsePage * PatchTiles + std::atoi(_key + 11) - 1;
		if (on) return num(e.browseBank == e.bank && i == e.index);
		return put(i < static_cast<int>(br.names.size()) ? br.names[static_cast<size_t>(i)] : "");
	}
	if (k == "octave_transpose") return num(e.octave.load());
	if (k.rfind("tone_sw_", 0) == 0)
	{
		std::lock_guard<std::mutex> g(e.mu);
		return num((e.toneMask() >> std::atoi(_key + 8)) & 1);
	}
	if (const auto* mc = Impl::macro(_key)) return num(e.mean(e.toneValues(mc->suffix)) - mc->bias);
	if (k.rfind("wavename_", 0) == 0)
	{
		const int t = _key[9] - '0';
		const auto& list = e.waveList(t);
		const int w = e.waveNumber(t);
		return put(std::to_string(w + 1) + "  " + (w < static_cast<int>(list.size()) ? list[static_cast<size_t>(w)] : std::string("--")));
	}
	if (k.rfind("wavetile_", 0) == 0 && k.size() > 11)
	{
		const int t = _key[9] - '0';
		const auto& list = e.waveList(t);
		const int w = e.wavePageOf(t) * WaveTiles + std::atoi(_key + 11) - 1;
		if (on) return num(w == e.waveNumber(t));
		return put(w < static_cast<int>(list.size()) ? std::to_string(w + 1) + "  " + list[static_cast<size_t>(w)] : std::string());
	}
	if (k.rfind("wavepage_", 0) == 0 && k.size() == 10)
	{
		const int t = _key[9] - '0';
		const auto& list = e.waveList(t);
		if (list.empty())
			return put("NO CARD");
		return put(std::to_string(e.wavePageOf(t) + 1) + " / " + std::to_string((static_cast<int>(list.size()) + WaveTiles - 1) / WaveTiles));
	}
	if (const auto* p = findParam(_key))
	{
		std::lock_guard<std::mutex> g(e.mu);
		return num(readParam(e.patch, *p));
	}
	return false;
}
}
