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

#ifndef TRGKASIO_KSHALFSTREAM_H
#define TRGKASIO_KSHALFSTREAM_H

#include "KsHeaders.h"
#include "audioOutputs/Direct/HalfStream.h"
#include <string>

/** A HalfStream on a kernel streaming render pin. failedStep() names the KS request that failed. */
class KsHalfStream : public HalfStream {
public:
    /** Opens the pin with halves of about halfFrames frames; see halfFrames(). */
    virtual DWORD open(const std::wstring &filterPath, ULONG pinId, const WAVEFORMATEXTENSIBLE &format,
                       size_t halfFrames) = 0;
};

#endif //TRGKASIO_KSHALFSTREAM_H
