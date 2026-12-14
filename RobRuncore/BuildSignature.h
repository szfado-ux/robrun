#pragma once

#include "MemoryReader.h"
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace robrun::build {

    struct ModuleSignature {
        std::wstring_view module_name{};
        uint32_t expected_time_date_stamp{ 0xFFFFFFFFu };
        uint32_t expected_size_of_image{ 0xFFFFFFFFu };
    };

    struct VerifiedBuildSignatures {
        // Uzupelnij wartosci dla konkretnego buildu gry (brak danych w rozmowie).
        static inline constexpr ModuleSignature kGameAssembly{
            L"GameAssembly.dll",
            0xFFFFFFFFu,
            0xFFFFFFFFu };

        static inline constexpr ModuleSignature kUnityPlayer{
            L"UnityPlayer.dll",
            0xFFFFFFFFu,
            0xFFFFFFFFu };
    };

    enum class SignatureStatus : uint32_t {
        Matched = 0,
        Unconfigured,
        InvalidDosHeader,
        InvalidPeHeader,
        TimestampMismatch,
        ImageSizeMismatch,
        ReadError
    };

    struct SignatureCheckResult {
        SignatureStatus status{ SignatureStatus::ReadError };
        uint32_t actual_time_date_stamp{ 0 };
        uint32_t actual_size_of_image{ 0 };
        mem::ReadError read_error{ mem::ReadError::None };

        [[nodiscard]] constexpr bool matched() const noexcept {
            return status == SignatureStatus::Matched;
        }
    };

    [[nodiscard]] inline SignatureCheckResult check_pe_module(
        const mem::IMemoryReader& reader,
        uint64_t module_base,
        const ModuleSignature& expected) noexcept {
        SignatureCheckResult out{};
        if (module_base == 0) {
            out.read_error = mem::ReadError::NullAddress;
            return out;
        }

        auto dos_magic = reader.read<uint16_t>(module_base);
        if (!dos_magic.ok()) {
            out.read_error = dos_magic.error;
            return out;
        }
        if (dos_magic.value != 0x5A4Du) { // 'MZ'
            out.status = SignatureStatus::InvalidDosHeader;
            return out;
        }

        auto e_lfanew = reader.read<int32_t>(module_base + 0x3Cu);
        if (!e_lfanew.ok()) {
            out.read_error = e_lfanew.error;
            return out;
        }
        if (e_lfanew.value <= 0) {
            out.status = SignatureStatus::InvalidPeHeader;
            return out;
        }

        const uint64_t nt_headers = module_base + static_cast<uint64_t>(e_lfanew.value);
        auto pe_sig = reader.read<uint32_t>(nt_headers);
        if (!pe_sig.ok()) {
            out.read_error = pe_sig.error;
            return out;
        }
        if (pe_sig.value != 0x00004550u) { // 'PE\0\0'
            out.status = SignatureStatus::InvalidPeHeader;
            return out;
        }

        // FileHeader: Machine (2B), NumberOfSections (2B), TimeDateStamp (4B at +0x08 from NtHeaders)
        auto ts = reader.read<uint32_t>(nt_headers + 0x08u);
        if (!ts.ok()) {
            out.read_error = ts.error;
            return out;
        }
        out.actual_time_date_stamp = ts.value;

        // OptionalHeader64 starts at nt_headers + 0x18; SizeOfImage is at +0x38 from OptionalHeader64 (+0x50 from NtHeaders)
        auto size_img = reader.read<uint32_t>(nt_headers + 0x50u);
        if (!size_img.ok()) {
            out.read_error = size_img.error;
            return out;
        }
        out.actual_size_of_image = size_img.value;

        if (expected.expected_time_date_stamp == 0xFFFFFFFFu ||
            expected.expected_size_of_image == 0xFFFFFFFFu) {
            out.status = SignatureStatus::Unconfigured;
            return out;
        }
        if (out.actual_time_date_stamp != expected.expected_time_date_stamp) {
            out.status = SignatureStatus::TimestampMismatch;
            return out;
        }
        if (out.actual_size_of_image != expected.expected_size_of_image) {
            out.status = SignatureStatus::ImageSizeMismatch;
            return out;
        }

        out.status = SignatureStatus::Matched;
        return out;
    }

} // namespace robrun::build#pragma once
