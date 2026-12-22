// Copyright (C) 2026 Hyunwoo Park
//
// This file is part of trgkASIO.
//
// trgkASIO is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 2 of the License, or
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


#ifndef TRGKASIO_ADVANCEDPAGE_H
#define TRGKASIO_ADVANCEDPAGE_H

#include "PrefPage.h"

/** Language, channel count and logging. */
class AdvancedPage : public PrefPage {
public:
    using PrefPage::PrefPage;

    std::wstring apply(UserPref *pref, HWND *hInvalid) override;

protected:
    void build() override;

    void onCommand(int id, int code) override;
};

#endif //TRGKASIO_ADVANCEDPAGE_H
