// Copyright (C) 2026 Hyunwoo Park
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
//

#ifndef TRGKASIO_KSHEADERS_H
#define TRGKASIO_KSHEADERS_H

// Kernel streaming headers need these in this order. ks.h redefines GUID_NULL
// as a macro, so cguid.h has to come before it.
#include <Windows.h>
#include <objbase.h>
#include <cguid.h>
#include <winioctl.h>
#include <mmsystem.h>
#include <mmreg.h>
#include <ks.h>
#include <ksmedia.h>

#endif //TRGKASIO_KSHEADERS_H
