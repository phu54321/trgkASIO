// Copyright (C) 2023 Hyun Woo Park
//
// This file is part of trgkASIO.
//
// trgkASIO is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// trgkASIO is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with trgkASIO.  If not, see <http://www.gnu.org/licenses/>.


#ifndef TRGKASIO_HOMEDIRFILEPATH_H
#define TRGKASIO_HOMEDIRFILEPATH_H

#include <string>
#include <Windows.h>

using tstring = std::basic_string<TCHAR>;

/** Uses `path` in place of the user's home and local app data folders, so tests don't touch the real files. */
void setHomeDirForTest(const tstring &path);

tstring homeDirFilePath(const tstring &filename);

/** A path under %LOCALAPPDATA%. */
tstring localAppDataFilePath(const tstring &relPath);

FILE *homeDirFOpen(const TCHAR *relPath, const TCHAR *mode);

#endif //TRGKASIO_HOMEDIRFILEPATH_H
