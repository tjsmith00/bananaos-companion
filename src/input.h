#pragma once
// banana-ui: buttons and touch from evdev. Every input device that has buttons or a touchscreen is opened; the
// buttons are mapped to the UI's (Nintendo layout, as the RG DS's joypad driver reports them), and the touchscreen
// on the bottom panel's I2C bus becomes taps and drags on screen 1.
#include <functional>
#include <string>
#include <vector>

namespace banana
{
	enum class Key { NONE, LEFT, RIGHT, UP, DOWN, A, B, X, Y, L, R, START, SELECT, MENU, OTHER };	// (OTHER: back, L3, R3 - the menu's no use; the game panel's by code)

	struct InputEvent
	{
		enum Type { PRESS, RELEASE, TOUCH_DOWN, TOUCH_MOVE, TOUCH_UP } type;
		Key key = Key::NONE;
		int code = 0;			// the evdev code of a button (L2 and L, back: the game panel's Companion button)
		int screen = 1;
		float x = 0, y = 0;		// panel px
		double t = 0;			// when the kernel had it: CLOCK_MONOTONIC ms (BANANA_FRAME_STATS's press-to-panel delay)
	};

	// one stick axis as a d-pad direction: dir held now (-1, 0, 1), v the axis from its centre, half its half range.
	// Pressed past half way out, let go back under a third (a deadzone, and no flicker at the edge); flicked straight
	// to the other side, the other direction
	int stickStep(int dir, int v, int half);

	class Input
	{
	public:
		~Input() { close(); }
		// bottomTouch: a fragment of the bottom touchscreen's device path ("fe5e0000.i2c")
		void open(const std::string& bottomTouch, int panelW, int panelH);
		// the pads' left sticks alone, as LEFT, RIGHT, UP and DOWN (beside a game: the buttons and the touch are its own)
		void openStick();
		// the pads that have any of these buttons (evdev codes), for these alone: nothing else of theirs wakes the reader
		void openButtons(const std::vector<int>& codes);
		void close();
		// a device came or went in /dev/input (watched with inotify): open() again to take it
		bool rescanDue() { bool r = rescan; rescan = false; return r; }
		int fds(int* out, int max) const;	// the device and watch fds, up to max: no allocation in the frame loop
		// a touchscreen on that screen (0 top, 1 bottom): the RG DS has one on each, the RG DS Plus only the bottom one
		bool hasTouch(int screen) const;
		bool has(int code) const;		// a device opened has this button
		bool isDown(int code) const;	// and holds it now
		// read what is waiting on fd; events go to sink
		void read(int fd, const std::function<void(const InputEvent&)>& sink);

	private:
		struct Dev
		{
			int fd = -1;
			bool touch = false, pointer = false;	// pointer: an absolute pointer whose button is BTN_LEFT
			int screen = 1;
			int minX = 0, maxX = 0, minY = 0, maxY = 0;
			int x = 0, y = 0;
			bool down = false, wasDown = false, moved = false;
			int hatX = 0, hatY = 0;
			// the left stick as a d-pad (ABS_X/ABS_Y of a pad: the RG DS's retrogame_joypad, -1800..1800 at rest 0):
			// its centre and half range, and which way each axis is held now (-1, 0, 1)
			bool stick = false;
			int stickMid[2] = { 0, 0 }, stickHalf[2] = { 1, 1 }, stickDir[2] = { 0, 0 };
		};
		void openDevices(const std::string& bottomTouch);
		std::vector<Dev> devs;
		bool stickOnly = false;
		std::vector<int> only;		// (openButtons: their codes)
		int pw = 640, ph = 480;
		int watch = -1;
		bool rescan = false;
	};

	// one button of the pad, read beside a game that has the pad too. With F held it is the emulator's hotkey (F + L2 is
	// BananaDS's screenshot): no press of ours
	class PadButton
	{
	public:
		explicit PadButton(int code) : code(code) {}	// (0: none, nothing is opened)
		void open();
		bool there() const { return pad; }			// a pad has it
		int presses();									// how many since the last call (one call a turn when none)
		bool take(const InputEvent& e);					// whether this one is a press of it (presses, and the tests)

	private:
		const int code;
		bool held = false;	// F
		bool pad = false;
		Input input;
	};
}
