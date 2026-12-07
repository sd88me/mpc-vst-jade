// Jade engine for MPC: gearmulator's JD-990 board on a thread of its own, behind the string-key interface the JV-880
// port's front end uses (set / get / midi / render).
//
// The engine holds the authoritative copy of the temp patch (486 bytes): a patch load fills it from the bank, an edit changes
// it and is sent to the board as a DT1, and state / favourites are that copy. The board is never queried.
#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace jade
{
	class Engine
	{
	public:
		// _dataDir holds roms/ (firmware, the three wave chips, SR-JV80 boards) and banks/ (your SysEx / MIDI files).
		// Returns at once: the ROMs load on the engine's own thread.
		explicit Engine(const std::string& _dataDir);
		~Engine();

		Engine(const Engine&) = delete;
		Engine& operator=(const Engine&) = delete;

		// One caller at a time (the front end's lock) for set / get / getState. midi, render and set("host_block") are for
		// the audio thread and need no lock.
		void set(const char* _key, const char* _value);
		bool get(const char* _key, char* _out, int _size);
		std::string getState();
		void midi(const uint8_t* _msg, int _len, int _sampleOffset);

		// Audio thread, lock free: _frames stereo samples at 44.1 kHz.
		void render(float* _left, float* _right, int _frames);

	private:
		struct Impl;
		std::unique_ptr<Impl> m;
	};
}
