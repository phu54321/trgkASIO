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


#ifndef TRGKASIO_SOUNDPAGE_H
#define TRGKASIO_SOUNDPAGE_H

#include <optional>
#include "PrefPage.h"

/** Which devices play the sound, and the reset hotkey. */
class SoundPage : public PrefPage {
public:
    using PrefPage::PrefPage;

    std::wstring apply(UserPref *pref, HWND *hInvalid) override;

protected:
    void build() override;

    void onCommand(int id, int code) override;

private:
    /** The device whose backend the connection combo box edits, if it is known. */
    std::optional<DeviceList::Device> mainDevice() const;

    /** Shows the backend of the selected main output. */
    void updateConnection();

    void setConnection(int index);

    void addExtra(const std::wstring &value, bool muted, int index);

    void removeExtra(int index);

    void editExtra();

    void updateExtraButtons();

    void updateLoopbackControls();

    // Holds every device's backend, so the choice for each main output is kept.
    std::map<std::wstring, OutputBackend> _outputBackend = _state.saved.outputBackendOverride;
    Hotkey _resetHotkey = _state.saved.resetHotkey;
    std::vector<std::wstring> _mainValues;
    // In the order of the list box.
    std::vector<std::wstring> _extraValues;
    std::set<std::wstring> _mutedOutputs;
    std::vector<std::wstring> _loopbackValues;
};

#endif //TRGKASIO_SOUNDPAGE_H
