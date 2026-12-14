#pragma once

#include "MemoryReader.h"
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace robrun::sdk {

    struct Il2CppLayout {
        uint32_t string_length_offset{ 0x18 };
        uint32_t string_chars_offset{ 0x1C };

        uint32_t array_max_length_offset{ 0x18 };
        uint32_t array_data_offset{ 0x20 };

        uint32_t list_items_offset{ 0x10 };
        uint32_t list_size_offset{ 0x18 };

        size_t max_string_chars{ 4096 };
        size_t max_array_elements{ 65536 };
    };

    class Il2CppReader final {
    public:
        explicit Il2CppReader(const mem::IMemoryReader& reader, Il2CppLayout layout = {}) noexcept
            : reader_(reader), layout_(layout) {}

        [[nodiscard]] const Il2CppLayout& layout() const noexcept { return layout_; }
        void set_layout(Il2CppLayout layout) noexcept { layout_ = layout; }

        [[nodiscard]] static constexpr bool is_plausible_user_ptr(uint64_t addr) noexcept {
            return addr != 0 && addr < 0x00007FFFFFFFFFFFULL;
        }

        [[nodiscard]] mem::Result<uint64_t> read_ptr(uint64_t address) const noexcept {
            if (!is_plausible_user_ptr(address)) {
                return mem::Result<uint64_t>::fail(mem::ReadError::NullAddress);
            }
            return reader_.read<uint64_t>(address);
        }

        template <typename T>
        [[nodiscard]] mem::Result<T> read_field(uint64_t instance_ptr, uint32_t offset) const noexcept {
            static_assert(std::is_trivially_copyable_v<T>, "T must be trivially copyable");
            if (!is_plausible_user_ptr(instance_ptr)) {
                return mem::Result<T>::fail(mem::ReadError::NullAddress);
            }

            const uint64_t target = instance_ptr + static_cast<uint64_t>(offset);
            if (!is_plausible_user_ptr(target)) {
                return mem::Result<T>::fail(mem::ReadError::NullAddress);
            }
            return reader_.read<T>(target);
        }

        [[nodiscard]] mem::Result<uint64_t> read_chain(
            uint64_t base_address,
            std::span<const uint32_t> offsets) const noexcept {
            if (!is_plausible_user_ptr(base_address)) {
                return mem::Result<uint64_t>::fail(mem::ReadError::NullAddress);
            }

            uint64_t current = base_address;
            for (uint32_t off : offsets) {
                auto next = read_field<uint64_t>(current, off);
                if (!next.ok()) {
                    return mem::Result<uint64_t>::fail(next.error);
                }
                if (!is_plausible_user_ptr(next.value)) {
                    return mem::Result<uint64_t>::fail(mem::ReadError::NullAddress);
                }
                current = next.value;
            }
            return mem::Result<uint64_t>::success(current);
        }

        [[nodiscard]] mem::Result<std::string> read_il2cpp_string_utf8(uint64_t str_ptr) const {
            if (!is_plausible_user_ptr(str_ptr)) {
                return mem::Result<std::string>::fail(mem::ReadError::NullAddress);
            }

            auto len_res = read_field<int32_t>(str_ptr, layout_.string_length_offset);
            if (!len_res.ok()) {
                return mem::Result<std::string>::fail(len_res.error);
            }

            const int32_t raw_len = len_res.value;
            if (raw_len < 0 || static_cast<size_t>(raw_len) > layout_.max_string_chars) {
                return mem::Result<std::string>::fail(mem::ReadError::InvalidSize);
            }
            if (raw_len == 0) {
                return mem::Result<std::string>::success(std::string{});
            }

            const size_t char_count = static_cast<size_t>(raw_len);
            std::vector<char16_t> utf16(char_count);

            const uint64_t chars_addr = str_ptr + static_cast<uint64_t>(layout_.string_chars_offset);
            const mem::ReadError err = reader_.read_bytes(
                chars_addr,
                std::as_writable_bytes(std::span<char16_t>(utf16)));
            if (err != mem::ReadError::None) {
                return mem::Result<std::string>::fail(err);
            }

            return mem::Result<std::string>::success(utf16_to_utf8(utf16));
        }

        template <typename T>
        [[nodiscard]] mem::Result<std::vector<T>> read_il2cpp_array(uint64_t array_ptr) const {
            static_assert(std::is_trivially_copyable_v<T>, "T must be trivially copyable");
            if (!is_plausible_user_ptr(array_ptr)) {
                return mem::Result<std::vector<T>>::fail(mem::ReadError::NullAddress);
            }

            auto count_res = read_field<int32_t>(array_ptr, layout_.array_max_length_offset);
            if (!count_res.ok()) {
                return mem::Result<std::vector<T>>::fail(count_res.error);
            }

            const int32_t raw_count = count_res.value;
            if (raw_count < 0 || static_cast<size_t>(raw_count) > layout_.max_array_elements) {
                return mem::Result<std::vector<T>>::fail(mem::ReadError::InvalidSize);
            }
            if (raw_count == 0) {
                return mem::Result<std::vector<T>>::success(std::vector<T>{});
            }

            const size_t count = static_cast<size_t>(raw_count);
            const uint64_t data_addr = array_ptr + static_cast<uint64_t>(layout_.array_data_offset);

            std::vector<T> out(count);
            const mem::ReadError err = reader_.read_bytes(
                data_addr,
                std::as_writable_bytes(std::span<T>(out)));
            if (err != mem::ReadError::None) {
                return mem::Result<std::vector<T>>::fail(err);
            }

            return mem::Result<std::vector<T>>::success(std::move(out));
        }

        template <typename T>
        [[nodiscard]] mem::Result<std::vector<T>> read_il2cpp_list(uint64_t list_ptr) const {
            static_assert(std::is_trivially_copyable_v<T>, "T must be trivially copyable");
            if (!is_plausible_user_ptr(list_ptr)) {
                return mem::Result<std::vector<T>>::fail(mem::ReadError::NullAddress);
            }

            auto size_res = read_field<int32_t>(list_ptr, layout_.list_size_offset);
            if (!size_res.ok()) {
                return mem::Result<std::vector<T>>::fail(size_res.error);
            }

            const int32_t raw_size = size_res.value;
            if (raw_size < 0 || static_cast<size_t>(raw_size) > layout_.max_array_elements) {
                return mem::Result<std::vector<T>>::fail(mem::ReadError::InvalidSize);
            }
            if (raw_size == 0) {
                return mem::Result<std::vector<T>>::success(std::vector<T>{});
            }

            auto items_arr_res = read_field<uint64_t>(list_ptr, layout_.list_items_offset);
            if (!items_arr_res.ok() || !is_plausible_user_ptr(items_arr_res.value)) {
                return mem::Result<std::vector<T>>::fail(mem::ReadError::NullAddress);
            }

            auto cap_res = read_field<int32_t>(items_arr_res.value, layout_.array_max_length_offset);
            if (!cap_res.ok()) {
                return mem::Result<std::vector<T>>::fail(cap_res.error);
            }
            if (cap_res.value < raw_size) {
                return mem::Result<std::vector<T>>::fail(mem::ReadError::InvalidSize);
            }

            const size_t count = static_cast<size_t>(raw_size);
            const uint64_t data_addr = items_arr_res.value + static_cast<uint64_t>(layout_.array_data_offset);

            std::vector<T> out(count);
            const mem::ReadError err = reader_.read_bytes(
                data_addr,
                std::as_writable_bytes(std::span<T>(out)));
            if (err != mem::ReadError::None) {
                return mem::Result<std::vector<T>>::fail(err);
            }

            return mem::Result<std::vector<T>>::success(std::move(out));
        }

    private:
        static std::string utf16_to_utf8(std::span<const char16_t> input) {
            std::string out;
            out.reserve(input.size());

            for (size_t i = 0; i < input.size(); ++i) {
                uint32_t cp = static_cast<uint16_t>(input[i]);

                if (cp >= 0xD800 && cp <= 0xDBFF && (i + 1) < input.size()) {
                    const uint32_t trail = static_cast<uint16_t>(input[i + 1]);
                    if (trail >= 0xDC00 && trail <= 0xDFFF) {
                        cp = 0x10000 + (((cp - 0xD800) << 10) | (trail - 0xDC00));
                        ++i;
                    }
                }

                if (cp <= 0x7F) {
                    out.push_back(static_cast<char>(cp));
                }
                else if (cp <= 0x7FF) {
                    out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
                    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                }
                else if (cp <= 0xFFFF) {
                    out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
                    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                }
                else {
                    out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
                    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
                    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                }
            }

            return out;
        }

        const mem::IMemoryReader& reader_;
        Il2CppLayout layout_{};
    };

} // namespace robrun::sdk