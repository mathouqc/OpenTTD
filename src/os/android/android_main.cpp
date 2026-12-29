/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file android_main.cpp Main entry for Android (mobile-ui fork). */

#include "../../stdafx.h"
#include "../../openttd.h"
#include "../../crashlog.h"
#include "../../core/random_func.hpp"
#include "../../string_func.h"

#include <SDL.h>
#include <android/log.h>
#include <thread>
#include <time.h>
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>

#include "../../safeguards.h"

/**
 * Send stdout and stderr, where OpenTTD writes its debug output and error
 * messages, to the Android log (adb logcat -s OpenTTD).
 */
static void RedirectOutputToLog()
{
	static int pipe_fds[2];
	if (pipe(pipe_fds) != 0) return;
	setvbuf(stdout, nullptr, _IOLBF, 0);
	setvbuf(stderr, nullptr, _IONBF, 0);
	dup2(pipe_fds[1], STDOUT_FILENO);
	dup2(pipe_fds[1], STDERR_FILENO);

	std::thread([]() {
		char buffer[1024];
		std::string line;
		ssize_t n;
		while ((n = read(pipe_fds[0], buffer, sizeof(buffer))) > 0) {
			line.append(buffer, n);
			for (size_t end; (end = line.find('\n')) != std::string::npos; line.erase(0, end + 1)) {
				__android_log_write(ANDROID_LOG_INFO, "OpenTTD", line.substr(0, end).c_str());
			}
		}
	}).detach();
}

/**
 * Entry point called by SDL's Java activity once the app's surface exists.
 *
 * The Java side (OpenTTDActivity) unpacks the game data from the APK into the
 * "game" folder of the app's external files folder before starting. That
 * becomes the working directory, where the game data is found. The files
 * folder itself is HOME, under which the config, saves and screenshots are
 * kept. They must differ: OpenTTD never scans HOME itself for game data.
 * The files folder can be reached over USB with `adb` at
 * /sdcard/Android/data/PACKAGE/files, where PACKAGE is the app's package name.
 * @param argc Number of arguments.
 * @param argv Arguments.
 * @return Never returns: it ends the process with OpenTTD's exit code.
 */
extern "C" int SDL_main(int argc, char *argv[]) // Exported: SDL_main.h declares it with default visibility.
{
	RedirectOutputToLog();

	/* Landscape only; without this SDL lets the window rotate freely. */
	SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");

	const char *dir = SDL_AndroidGetExternalStoragePath();
	if (dir == nullptr) dir = SDL_AndroidGetInternalStoragePath();
	if (dir != nullptr) {
		setenv("HOME", dir, 1);
		std::string game_dir = std::string(dir) + "/game";
		if (chdir(game_dir.c_str()) != 0) SDL_Log("OpenTTD: could not enter %s", game_dir.c_str());
	}

	std::vector<std::string_view> params;
	for (int i = 0; i < argc; ++i) {
		StrMakeValidInPlace(argv[i]);
		params.emplace_back(argv[i]);
	}

	CrashLog::InitialiseCrashLog();

	SetRandomSeed(time(nullptr));

	signal(SIGPIPE, SIG_IGN);

	int ret = openttd_main(params);

	/* End the whole process, as SDL's README-android advises. Android keeps the
	 * process alive after SDL_main returns, and the next launch from the icon
	 * would call SDL_main again with OpenTTD's state from this run still set
	 * (e.g. _exit_game), so the game would close at once. */
	exit(ret);
}
