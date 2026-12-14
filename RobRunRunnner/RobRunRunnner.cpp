#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <winioctl.h>
#include "Il2CppLocalTest.h"
#include "BuildSignature.h"
#include "ConfigManager.h"
#include "GameStateReader.h"
#include "Il2CppReader.h"
#include "MemoryReader.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <span>
#include <string_view>

namespace {

    // Kontrakt IOCTL miedzy aplikacja ring-3 a sterownikiem/hiperwizorem.
    // Dopasuj kody, nazwy oraz pola struktur do wlasnego backendu.
    constexpr DWORD kBridgeDeviceType = 0x8000;

    constexpr DWORD kIoctlAttachProcess = CTL_CODE(
        kBridgeDeviceType, 0x801, METHOD_BUFFERED, FILE_ANY_ACCESS);

    constexpr DWORD kIoctlGetModuleBase = CTL_CODE(
        kBridgeDeviceType, 0x802, METHOD_BUFFERED, FILE_ANY_ACCESS);

    constexpr DWORD kIoctlTranslateVa = CTL_CODE(
        kBridgeDeviceType, 0x803, METHOD_BUFFERED, FILE_ANY_ACCESS);

    constexpr DWORD kIoctlReadPhysical = CTL_CODE(
        kBridgeDeviceType, 0x804, METHOD_BUFFERED, FILE_ANY_ACCESS);

#pragma pack(push, 1)
    struct BridgeAttachRequest {
        uint32_t pid;
        uint32_t reserved;
        uint64_t out_cr3;
        int32_t nt_status;
    };

    struct BridgeModuleRequest {
        uint32_t pid;
        uint32_t reserved;
        wchar_t module_name[64];
        uint64_t out_base;
        int32_t nt_status;
    };

    struct BridgeTranslateRequest {
        uint64_t cr3;
        uint64_t virtual_address;
        uint64_t out_physical_address;
        int32_t nt_status;
    };

    struct BridgeReadPhysHeader {
        uint64_t physical_address;
        uint64_t size;
        int32_t nt_status;
        uint32_t reserved;
    };
#pragma pack(pop)

    class DriverHypervisorBridge final : public robrun::mem::IHypervisorBridge {
    public:
        DriverHypervisorBridge() noexcept = default;

        ~DriverHypervisorBridge() override {
            disconnect();
        }

        DriverHypervisorBridge(const DriverHypervisorBridge&) = delete;
        DriverHypervisorBridge& operator=(const DriverHypervisorBridge&) = delete;

        bool connect(
            std::wstring_view device_path,
            DWORD target_pid,
            DWORD* out_win32_error = nullptr) noexcept {
            disconnect();
            target_pid_ = target_pid;

            if (device_path.empty() || target_pid == 0) {
                if (out_win32_error != nullptr) {
                    *out_win32_error = ERROR_INVALID_PARAMETER;
                }
                return false;
            }

            device_handle_ = ::CreateFileW(
                device_path.data(),
                GENERIC_READ | GENERIC_WRITE,
                FILE_SHARE_READ | FILE_SHARE_WRITE,
                nullptr,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL,
                nullptr);

            if (device_handle_ == INVALID_HANDLE_VALUE) {
                if (out_win32_error != nullptr) {
                    *out_win32_error = ::GetLastError();
                }
                device_handle_ = nullptr;
                return false;
            }

            BridgeAttachRequest req{};
            req.pid = target_pid;

            DWORD bytes_returned = 0;
            const BOOL ok = ::DeviceIoControl(
                device_handle_,
                kIoctlAttachProcess,
                &req,
                static_cast<DWORD>(sizeof(req)),
                &req,
                static_cast<DWORD>(sizeof(req)),
                &bytes_returned,
                nullptr);

            if (!ok || req.nt_status < 0 || req.out_cr3 == 0) {
                if (out_win32_error != nullptr) {
                    *out_win32_error = !ok ? ::GetLastError() : ERROR_GEN_FAILURE;
                }
                disconnect();
                return false;
            }

            cr3_ = req.out_cr3;
            connected_ = true;
            if (out_win32_error != nullptr) {
                *out_win32_error = ERROR_SUCCESS;
            }
            return true;
        }

        void disconnect() noexcept {
            if (device_handle_ != nullptr && device_handle_ != INVALID_HANDLE_VALUE) {
                ::CloseHandle(device_handle_);
            }
            device_handle_ = nullptr;
            connected_ = false;
            target_pid_ = 0;
            cr3_ = 0;
        }

        [[nodiscard]] bool is_ready() const noexcept override {
            return connected_ && device_handle_ != nullptr && device_handle_ != INVALID_HANDLE_VALUE;
        }

        [[nodiscard]] uint64_t cr3() const noexcept {
            return cr3_;
        }

        [[nodiscard]] uint64_t query_module_base(std::wstring_view module_name) const noexcept {
            if (!is_ready() || module_name.empty()) {
                return 0;
            }

            BridgeModuleRequest req{};
            req.pid = target_pid_;
            const size_t copy_len = (module_name.size() < 63) ? module_name.size() : 63;
            std::memcpy(req.module_name, module_name.data(), copy_len * sizeof(wchar_t));
            req.module_name[copy_len] = L'\0';

            DWORD bytes_returned = 0;
            const BOOL ok = ::DeviceIoControl(
                device_handle_,
                kIoctlGetModuleBase,
                &req,
                static_cast<DWORD>(sizeof(req)),
                &req,
                static_cast<DWORD>(sizeof(req)),
                &bytes_returned,
                nullptr);

            if (!ok || req.nt_status < 0) {
                return 0;
            }
            return req.out_base;
        }

        [[nodiscard]] robrun::mem::Result<uint64_t> translate_va(
            uint64_t cr3,
            uint64_t virtual_address) const noexcept override {
            if (!is_ready() || virtual_address == 0) {
                return robrun::mem::Result<uint64_t>::fail(robrun::mem::ReadError::BridgeUnavailable);
            }

            BridgeTranslateRequest req{};
            req.cr3 = (cr3 != 0) ? cr3 : cr3_;
            req.virtual_address = virtual_address;

            DWORD bytes_returned = 0;
            const BOOL ok = ::DeviceIoControl(
                device_handle_,
                kIoctlTranslateVa,
                &req,
                static_cast<DWORD>(sizeof(req)),
                &req,
                static_cast<DWORD>(sizeof(req)),
                &bytes_returned,
                nullptr);

            if (!ok || req.nt_status < 0 || req.out_physical_address == 0) {
                return robrun::mem::Result<uint64_t>::fail(robrun::mem::ReadError::BridgeUnavailable);
            }
            return robrun::mem::Result<uint64_t>::success(req.out_physical_address);
        }

        [[nodiscard]] robrun::mem::ReadError read_physical(
            uint64_t physical_address,
            std::span<std::byte> destination) const noexcept override {
            if (!is_ready()) {
                return robrun::mem::ReadError::BridgeUnavailable;
            }
            if (physical_address == 0 || destination.empty()) {
                return robrun::mem::ReadError::NullAddress;
            }

            const size_t total_size = sizeof(BridgeReadPhysHeader) + destination.size();
            if (total_size > static_cast<size_t>(MAXDWORD)) {
                return robrun::mem::ReadError::BridgeUnavailable;
            }

            constexpr size_t kStackCap = 4096;
            std::array<std::byte, kStackCap> stack_buf{};
            std::byte* buf_ptr = stack_buf.data();

            if (total_size > kStackCap) {
                buf_ptr = static_cast<std::byte*>(::VirtualAlloc(
                    nullptr, total_size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
                if (buf_ptr == nullptr) {
                    return robrun::mem::ReadError::BridgeUnavailable;
                }
            }

            auto* hdr = reinterpret_cast<BridgeReadPhysHeader*>(buf_ptr);
            hdr->physical_address = physical_address;
            hdr->size = destination.size();
            hdr->nt_status = 0;
            hdr->reserved = 0;

            DWORD bytes_returned = 0;
            const BOOL ok = ::DeviceIoControl(
                device_handle_,
                kIoctlReadPhysical,
                buf_ptr,
                static_cast<DWORD>(total_size),
                buf_ptr,
                static_cast<DWORD>(total_size),
                &bytes_returned,
                nullptr);

            robrun::mem::ReadError result = robrun::mem::ReadError::None;
            if (!ok || hdr->nt_status < 0 || bytes_returned < sizeof(BridgeReadPhysHeader) + destination.size()) {
                result = robrun::mem::ReadError::BridgeUnavailable;
            }
            else {
                std::memcpy(
                    destination.data(),
                    buf_ptr + sizeof(BridgeReadPhysHeader),
                    destination.size());
            }

            if (buf_ptr != stack_buf.data()) {
                ::VirtualFree(buf_ptr, 0, MEM_RELEASE);
            }
            return result;
        }

    private:
        HANDLE device_handle_{ nullptr };
        bool connected_{ false };
        DWORD target_pid_{ 0 };
        uint64_t cr3_{ 0 };
    };

    struct ProcessMatch {
        DWORD pid{ 0 };
        std::wstring_view matched_name{};
    };

    template <size_t N>
    ProcessMatch find_process_by_candidates(const std::array<std::wstring_view, N>& candidates) noexcept {
        const HANDLE snapshot = ::CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snapshot == INVALID_HANDLE_VALUE) {
            return {};
        }

        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);

        ProcessMatch match{};
        if (::Process32FirstW(snapshot, &entry)) {
            do {
                for (const std::wstring_view candidate : candidates) {
                    if (!candidate.empty() && _wcsicmp(entry.szExeFile, candidate.data()) == 0) {
                        match.pid = entry.th32ProcessID;
                        match.matched_name = candidate;
                        break;
                    }
                }
                if (match.pid != 0) {
                    break;
                }
            } while (::Process32NextW(snapshot, &entry));
        }

        ::CloseHandle(snapshot);
        return match;
    }

} // namespace

int main() {
    robrun::cfg::ConfigManager cfg_mgr;
    cfg_mgr.set_active_slot(robrun::cfg::ConfigSlot::Legit);
    cfg_mgr.active_profile().aimbot.enabled = true;
    cfg_mgr.active_profile().aimbot.fov_px = 65.0f;

    const auto save_res = cfg_mgr.save_to_file("robrun_config.bin");
    std::cout << "Config save ok: " << (save_res.ok() ? "yes" : "no") << '\n';

    robrun::cfg::ConfigManager loaded_mgr;
    const auto load_res = loaded_mgr.load_from_file("robrun_config.bin");
    std::cout << "Config load ok: " << (load_res.ok() ? "yes" : "no")
        << " FOV=" << loaded_mgr.profile(robrun::cfg::ConfigSlot::Legit).aimbot.fov_px << '\n';

    const auto exp_res = cfg_mgr.export_slot_to_clipboard(robrun::cfg::ConfigSlot::Legit);
    std::cout << "Clipboard export ok: " << (exp_res.ok() ? "yes" : "no") << '\n';

    const auto imp_res = loaded_mgr.import_slot_from_clipboard(robrun::cfg::ConfigSlot::Rage);
    std::cout << "Clipboard import ok: " << (imp_res.ok() ? "yes" : "no")
        << " RageFOV=" << loaded_mgr.profile(robrun::cfg::ConfigSlot::Rage).aimbot.fov_px << '\n';
    robrun::sdk::tests::run_il2cpp_local_self_test();
    DriverHypervisorBridge bridge;
    robrun::mem::HypervisorMemoryReader mem_reader(bridge, 0);
    robrun::sdk::Il2CppReader il2cpp(mem_reader);
    robrun::sdk::GameStateReader state_reader(mem_reader, il2cpp);

    constexpr std::array<std::wstring_view, 2> kProcessCandidates{ {
        L"ROB RUN.exe",
        L"RobRun.exe",
    } };

    const ProcessMatch match = find_process_by_candidates(kProcessCandidates);
    std::cout << "Target PID: " << match.pid << '\n';

    constexpr std::wstring_view kDevicePath = L"\\\\.\\RobRunBridge";
    if (match.pid != 0) {
        DWORD win32_err = ERROR_SUCCESS;
        if (bridge.connect(kDevicePath, match.pid, &win32_err)) {
            mem_reader.set_cr3(bridge.cr3());

            const uint64_t ga_base = bridge.query_module_base(L"GameAssembly.dll");
            const uint64_t up_base = bridge.query_module_base(L"UnityPlayer.dll");
            state_reader.set_module_bases(ga_base, up_base);

            std::cout << "Bridge ready: yes"
                << " | CR3=0x" << std::hex << bridge.cr3()
                << " GameAssembly=0x" << ga_base
                << " UnityPlayer=0x" << up_base << std::dec << '\n';
        }
        else {
            std::cout << "Bridge ready: no (win32_err=" << win32_err << ")\n";
        }
    }
    else {
        std::cout << "Bridge ready: no (process not running)\n";
    }

    std::cout << "Verified offsets: " << state_reader.verified_offset_count()
        << "/" << state_reader.total_offset_count() << '\n';

    const auto snap_res = state_reader.read_snapshot();
    std::cout << "Snapshot error: " << static_cast<uint32_t>(snap_res.error) << '\n';

    return 0;
}