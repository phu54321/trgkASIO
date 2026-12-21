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

#include "KsFilter.h"
#include <devicetopology.h>
#include <wrl/client.h>
#include <deque>
#include <set>

using Microsoft::WRL::ComPtr;

DWORD ksIoctl(HANDLE handle, DWORD code, void *in, ULONG inSize, void *out, ULONG outSize, ULONG *returned) {
    OVERLAPPED overlapped{};
    overlapped.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    DWORD bytes = 0;
    DWORD error = ERROR_SUCCESS;
    if (!DeviceIoControl(handle, code, in, inSize, out, outSize, &bytes, &overlapped)) {
        error = GetLastError();
        if (error == ERROR_IO_PENDING) {
            error = GetOverlappedResult(handle, &overlapped, &bytes, TRUE) ? ERROR_SUCCESS : GetLastError();
        }
    }
    CloseHandle(overlapped.hEvent);
    if (returned) *returned = bytes;
    return error;
}

DWORD ksGetProperty(HANDLE handle, const GUID &set, ULONG id, void *out, ULONG outSize) {
    KSPROPERTY property{};
    property.Set = set;
    property.Id = id;
    property.Flags = KSPROPERTY_TYPE_GET;
    ULONG returned;
    return ksIoctl(handle, IOCTL_KS_PROPERTY, &property, sizeof(property), out, outSize, &returned);
}

DWORD ksSetProperty(HANDLE handle, const GUID &set, ULONG id, void *in, ULONG inSize) {
    KSPROPERTY property{};
    property.Set = set;
    property.Id = id;
    property.Flags = KSPROPERTY_TYPE_SET;
    ULONG returned;
    return ksIoctl(handle, IOCTL_KS_PROPERTY, &property, sizeof(property), in, inSize, &returned);
}

HANDLE openKsFilter(const std::wstring &path) {
    return CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                       FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, nullptr);
}

DWORD ksCreateAudioPin(HANDLE filter, ULONG pinId, const WAVEFORMATEXTENSIBLE &format, ULONG interfaceId,
                       HANDLE *pin) {
    struct {
        KSPIN_CONNECT connect;
        KSDATAFORMAT dataFormat;
        WAVEFORMATEXTENSIBLE waveFormat;
    } request{};
    request.connect.Interface.Set = KSINTERFACESETID_Standard;
    request.connect.Interface.Id = interfaceId;
    request.connect.Medium.Set = KSMEDIUMSETID_Standard;
    request.connect.Medium.Id = KSMEDIUM_TYPE_ANYINSTANCE;
    request.connect.PinId = pinId;
    request.connect.PinToHandle = nullptr;
    request.connect.Priority.PriorityClass = KSPRIORITY_NORMAL;
    request.connect.Priority.PrioritySubClass = 1;

    request.dataFormat.FormatSize = sizeof(KSDATAFORMAT) + sizeof(WAVEFORMATEXTENSIBLE);
    request.dataFormat.SampleSize = format.Format.nBlockAlign;
    request.dataFormat.MajorFormat = KSDATAFORMAT_TYPE_AUDIO;
    request.dataFormat.SubFormat = format.SubFormat;
    request.dataFormat.Specifier = KSDATAFORMAT_SPECIFIER_WAVEFORMATEX;
    request.waveFormat = format;

    DWORD error = KsCreatePin(filter, &request.connect, GENERIC_READ | GENERIC_WRITE, pin);
    if (error != ERROR_SUCCESS) *pin = nullptr;
    return error;
}

DWORD ksSetPinState(HANDLE pin, KSSTATE *current, KSSTATE to) {
    while (*current != to) {
        auto next = (KSSTATE) (*current < to ? *current + 1 : *current - 1);
        DWORD error = ksSetProperty(pin, KSPROPSETID_Connection, KSPROPERTY_CONNECTION_STATE, &next, sizeof(next));
        if (error != ERROR_SUCCESS) return error;
        *current = next;
    }
    return ERROR_SUCCESS;
}

namespace {
    DWORD getPinProperty(HANDLE filter, ULONG pinId, ULONG id, void *out, ULONG outSize, ULONG *returned) {
        KSP_PIN property{};
        property.Property.Set = KSPROPSETID_Pin;
        property.Property.Id = id;
        property.Property.Flags = KSPROPERTY_TYPE_GET;
        property.PinId = pinId;
        return ksIoctl(filter, IOCTL_KS_PROPERTY, &property, sizeof(property), out, outSize, returned);
    }

    // For properties that return a KSMULTIPLE_ITEM followed by variable data.
    std::vector<uint8_t> getPinPropertyMultiple(HANDLE filter, ULONG pinId, ULONG id) {
        ULONG size = 0;
        DWORD error = getPinProperty(filter, pinId, id, nullptr, 0, &size);
        if (error != ERROR_MORE_DATA && error != ERROR_INSUFFICIENT_BUFFER && error != ERROR_SUCCESS) return {};
        if (size < sizeof(KSMULTIPLE_ITEM)) return {};
        std::vector<uint8_t> data(size);
        if (getPinProperty(filter, pinId, id, data.data(), size, &size) != ERROR_SUCCESS) return {};
        return data;
    }

    void streamingInterfaces(HANDLE filter, ULONG pinId, bool *looped, bool *standard) {
        *looped = *standard = false;
        auto data = getPinPropertyMultiple(filter, pinId, KSPROPERTY_PIN_INTERFACES);
        if (data.empty()) return;
        auto item = reinterpret_cast<KSMULTIPLE_ITEM *>(data.data());
        auto ids = reinterpret_cast<KSIDENTIFIER *>(item + 1);
        for (ULONG i = 0; i < item->Count; i++) {
            if (!IsEqualGUID(ids[i].Set, KSINTERFACESETID_Standard)) continue;
            if (ids[i].Id == KSINTERFACE_STANDARD_LOOPED_STREAMING) *looped = true;
            if (ids[i].Id == KSINTERFACE_STANDARD_STREAMING) *standard = true;
        }
    }

    std::vector<KsAudioRange> audioRanges(HANDLE filter, ULONG pinId) {
        std::vector<KsAudioRange> result;
        auto data = getPinPropertyMultiple(filter, pinId, KSPROPERTY_PIN_DATARANGES);
        if (data.empty()) return result;
        auto item = reinterpret_cast<KSMULTIPLE_ITEM *>(data.data());
        auto p = reinterpret_cast<uint8_t *>(item + 1);
        auto end = data.data() + data.size();
        for (ULONG i = 0; i < item->Count && p + sizeof(KSDATARANGE) <= end; i++) {
            auto range = reinterpret_cast<KSDATARANGE *>(p);
            if (IsEqualGUID(range->MajorFormat, KSDATAFORMAT_TYPE_AUDIO) && range->FormatSize >= sizeof(KSDATARANGE_AUDIO)) {
                auto audio = reinterpret_cast<KSDATARANGE_AUDIO *>(range);
                result.push_back({audio->MaximumChannels, audio->MinimumBitsPerSample, audio->MaximumBitsPerSample,
                                  audio->MinimumSampleFrequency, audio->MaximumSampleFrequency});
            }
            // Data ranges are 8-byte aligned.
            p += (range->FormatSize + 7) & ~7u;
        }
        return result;
    }

    void addRenderPins(const std::wstring &filterPath, std::vector<KsRenderPin> &pins) {
        HANDLE filter = openKsFilter(filterPath);
        if (filter == INVALID_HANDLE_VALUE) return;

        ULONG pinCount = 0;
        ULONG returned;
        getPinProperty(filter, 0, KSPROPERTY_PIN_CTYPES, &pinCount, sizeof(pinCount), &returned);
        for (ULONG pinId = 0; pinId < pinCount; pinId++) {
            KSPIN_DATAFLOW dataFlow{};
            KSPIN_COMMUNICATION communication{};
            if (getPinProperty(filter, pinId, KSPROPERTY_PIN_DATAFLOW, &dataFlow, sizeof(dataFlow), &returned) != ERROR_SUCCESS) continue;
            if (getPinProperty(filter, pinId, KSPROPERTY_PIN_COMMUNICATION, &communication, sizeof(communication), &returned) != ERROR_SUCCESS) continue;
            if (dataFlow != KSPIN_DATAFLOW_IN) continue;
            if (communication != KSPIN_COMMUNICATION_SINK && communication != KSPIN_COMMUNICATION_BOTH) continue;
            bool looped, standard;
            streamingInterfaces(filter, pinId, &looped, &standard);
            if (!looped && !standard) continue;

            KsRenderPin pin{filterPath, pinId, {}, {}, audioRanges(filter, pinId), looped, standard};
            getPinProperty(filter, pinId, KSPROPERTY_PIN_CINSTANCES, &pin.instances, sizeof(pin.instances), &returned);
            wchar_t name[256]{};
            if (getPinProperty(filter, pinId, KSPROPERTY_PIN_NAME, name, sizeof(name) - sizeof(wchar_t), &returned) == ERROR_SUCCESS) {
                pin.name = name;
            }
            pins.push_back(std::move(pin));
        }
        CloseHandle(filter);
    }

    // Device topology IDs look like "{2}.\\?\hdaudio#...", where the part from
    // "\\?\" on is the KS filter's device interface path.
    std::wstring filterPathFromTopologyId(const wchar_t *id) {
        std::wstring s(id);
        auto pos = s.find(L"\\\\?\\");
        return pos == std::wstring::npos ? std::wstring() : s.substr(pos);
    }

    ComPtr<IDeviceTopology> connectedTopology(IConnector *connector) {
        BOOL connected = FALSE;
        if (FAILED(connector->IsConnected(&connected)) || !connected) return nullptr;
        ComPtr<IConnector> other;
        if (FAILED(connector->GetConnectedTo(&other))) return nullptr;
        ComPtr<IPart> part;
        if (FAILED(other.As(&part))) return nullptr;
        ComPtr<IDeviceTopology> topology;
        if (FAILED(part->GetTopologyObject(&topology))) return nullptr;
        return topology;
    }
}

std::vector<KsRenderPin> findRenderPins(IMMDevice *endpoint, std::vector<std::wstring> *visitedFilters) {
    std::vector<KsRenderPin> pins;

    ComPtr<IDeviceTopology> endpointTopology;
    if (FAILED(endpoint->Activate(__uuidof(IDeviceTopology), CLSCTX_ALL, nullptr, &endpointTopology))) return pins;
    ComPtr<IConnector> endpointConnector;
    if (FAILED(endpointTopology->GetConnector(0, &endpointConnector))) return pins;

    // Breadth first from the filter the endpoint is attached to. For HD Audio
    // that is the topology filter, and the streaming pins live on the wave
    // filter one connection further. USB audio has both on one filter.
    std::deque<ComPtr<IDeviceTopology>> queue;
    std::set<std::wstring> visited;
    if (auto first = connectedTopology(endpointConnector.Get())) queue.push_back(first);

    while (!queue.empty() && visited.size() < 8) {
        auto topology = queue.front();
        queue.pop_front();

        LPWSTR id = nullptr;
        if (FAILED(topology->GetDeviceId(&id))) continue;
        std::wstring path = filterPathFromTopologyId(id);
        CoTaskMemFree(id);
        if (path.empty() || !visited.insert(path).second) continue;

        if (visitedFilters) visitedFilters->push_back(path);
        size_t before = pins.size();
        addRenderPins(path, pins);
        if (pins.size() > before) continue;

        UINT connectorCount = 0;
        topology->GetConnectorCount(&connectorCount);
        for (UINT i = 0; i < connectorCount; i++) {
            ComPtr<IConnector> connector;
            if (FAILED(topology->GetConnector(i, &connector))) continue;
            if (auto next = connectedTopology(connector.Get())) queue.push_back(next);
        }
    }
    return pins;
}
