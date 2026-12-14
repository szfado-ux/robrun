#pragma once

#include "Il2CppReader.h"
#include "MemoryReader.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <type_traits>
#include <vector>

namespace robrun::sdk::tests {

    // Pomocniczy bufor w pamieci procesu, aby przetestowac Il2CppReader bez sterownika.
    class FakeIl2CppHeap final {
    public:
        explicit FakeIl2CppHeap(size_t capacity_bytes = 64 * 1024)
            : buffer_(capacity_bytes, std::byte{ 0 }) {}

        [[nodiscard]] uint64_t base_addr() const noexcept {
            return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(buffer_.data()));
        }

        template <typename T>
        uint64_t alloc_value(const T& val) {
            static_assert(std::is_trivially_copyable_v<T>);
            const size_t addr = align_up(cursor_, alignof(T));
            ensure_size(addr + sizeof(T));
            std::memcpy(buffer_.data() + addr, &val, sizeof(T));
            cursor_ = addr + sizeof(T);
            return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(buffer_.data() + addr));
        }

        uint64_t alloc_bytes(size_t bytes, size_t alignment = 8) {
            const size_t addr = align_up(cursor_, alignment);
            ensure_size(addr + bytes);
            cursor_ = addr + bytes;
            return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(buffer_.data() + addr));
        }

        // Tworzy fake'owy obiekt System.String zgodny z domyslnym Il2CppLayout (0x18 len, 0x1C chars).
        uint64_t alloc_il2cpp_string(std::u16string_view text, const Il2CppLayout& layout = {}) {
            const size_t need = layout.string_chars_offset + text.size() * sizeof(char16_t);
            const uint64_t obj = alloc_bytes(need, 8);
            const auto len = static_cast<int32_t>(text.size());

            std::memcpy(
                reinterpret_cast<void*>(static_cast<uintptr_t>(obj + layout.string_length_offset)),
                &len,
                sizeof(len));
            if (!text.empty()) {
                std::memcpy(
                    reinterpret_cast<void*>(static_cast<uintptr_t>(obj + layout.string_chars_offset)),
                    text.data(),
                    text.size() * sizeof(char16_t));
            }
            return obj;
        }

        // Tworzy fake'owa tablice jednowymiarowa zgodna z Il2CppLayout (0x18 max_len, 0x20 data).
        template <typename T>
        uint64_t alloc_il2cpp_array(const std::vector<T>& items, const Il2CppLayout& layout = {}) {
            static_assert(std::is_trivially_copyable_v<T>);
            const size_t need = layout.array_data_offset + items.size() * sizeof(T);
            const uint64_t arr = alloc_bytes(need, 8);
            const auto count = static_cast<int32_t>(items.size());

            std::memcpy(
                reinterpret_cast<void*>(static_cast<uintptr_t>(arr + layout.array_max_length_offset)),
                &count,
                sizeof(count));
            if (!items.empty()) {
                std::memcpy(
                    reinterpret_cast<void*>(static_cast<uintptr_t>(arr + layout.array_data_offset)),
                    items.data(),
                    items.size() * sizeof(T));
            }
            return arr;
        }

        // Tworzy fake'owy System.Collections.Generic.List<T> (0x10 _items, 0x18 _size).
        template <typename T>
        uint64_t alloc_il2cpp_list(const std::vector<T>& items, const Il2CppLayout& layout = {}) {
            static_assert(std::is_trivially_copyable_v<T>);
            const uint64_t backing_arr = alloc_il2cpp_array(items, layout);
            const uint64_t list = alloc_bytes(layout.list_size_offset + sizeof(int32_t), 8);
            const auto size = static_cast<int32_t>(items.size());

            std::memcpy(
                reinterpret_cast<void*>(static_cast<uintptr_t>(list + layout.list_items_offset)),
                &backing_arr,
                sizeof(backing_arr));
            std::memcpy(
                reinterpret_cast<void*>(static_cast<uintptr_t>(list + layout.list_size_offset)),
                &size,
                sizeof(size));
            return list;
        }

    private:
        static size_t align_up(size_t val, size_t align) noexcept {
            if (align <= 1) {
                return val;
            }
            const size_t rem = val % align;
            return rem == 0 ? val : (val + (align - rem));
        }

        void ensure_size(size_t needed) {
            if (needed > buffer_.size()) {
                buffer_.resize(needed * 2, std::byte{ 0 });
            }
        }

        std::vector<std::byte> buffer_;
        size_t cursor_{ 0 };
    };

    inline bool run_il2cpp_local_self_test() {
        robrun::mem::LocalBufferMemoryReader local_reader;
        Il2CppLayout layout{};
        Il2CppReader il2cpp(local_reader, layout);
        FakeIl2CppHeap heap;

        // 1. Test lancucha wskaznikow (read_chain):
        // base_ptr -> [+0x10] -> ptr1 -> [+0x20] -> ptr2 (gdzie pod ptr2 lezy uint64_t 0xDEADBEEF)
        const uint64_t leaf_addr = heap.alloc_value<uint64_t>(0x00000000DEADBEEFULL);
        const uint64_t node1_addr = heap.alloc_bytes(0x28, 8);
        std::memcpy(
            reinterpret_cast<void*>(static_cast<uintptr_t>(node1_addr + 0x20ULL)),
            &leaf_addr,
            sizeof(leaf_addr));

        const uint64_t chain_base = heap.alloc_bytes(0x18, 8);
        std::memcpy(
            reinterpret_cast<void*>(static_cast<uintptr_t>(chain_base + 0x10ULL)),
            &node1_addr,
            sizeof(node1_addr));

        const uint32_t chain_offsets[] = { 0x10U, 0x20U };
        const auto chain_res = il2cpp.read_chain(chain_base, chain_offsets);

        uint64_t read_leaf = 0;
        bool chain_ok = chain_res.ok() && (chain_res.value == leaf_addr);
        if (chain_ok) {
            const auto val_res = local_reader.read<uint64_t>(chain_res.value);
            chain_ok = val_res.ok() && (val_res.value == 0x00000000DEADBEEFULL);
            read_leaf = val_res.value;
        }

        // 2. Test ciagu znakow UTF-16 -> UTF-8
        const uint64_t str_addr = heap.alloc_il2cpp_string(u"RobRun_Test_123", layout);
        const auto str_res = il2cpp.read_il2cpp_string_utf8(str_addr);
        const bool str_ok = str_res.ok() && (str_res.value == "RobRun_Test_123");

        // 3. Test tablicy IL2CPP
        const std::vector<float> expected_floats{ 1.5f, 2.25f, -9.0f, 42.0f };
        const uint64_t arr_addr = heap.alloc_il2cpp_array(expected_floats, layout);
        const auto arr_res = il2cpp.read_il2cpp_array<float>(arr_addr);
        const bool arr_ok = arr_res.ok() && (arr_res.value == expected_floats);

        // 4. Test listy IL2CPP (List<T>)
        const std::vector<uint64_t> expected_ptrs{ 0x1000ULL, 0x2000ULL, 0x3000ULL };
        const uint64_t list_addr = heap.alloc_il2cpp_list(expected_ptrs, layout);
        const auto list_res = il2cpp.read_il2cpp_list<uint64_t>(list_addr);
        const bool list_ok = list_res.ok() && (list_res.value == expected_ptrs);

        std::cout << "[Local IL2CPP Self-Test]\n"
            << "  read_chain:  " << (chain_ok ? "OK" : "FAIL")
            << " (val=0x" << std::hex << read_leaf << std::dec << ")\n"
            << "  string_utf8: " << (str_ok ? "OK" : "FAIL")
            << " (" << (str_res.ok() ? str_res.value : "<err>") << ")\n"
            << "  array<float>: " << (arr_ok ? "OK" : "FAIL")
            << " (count=" << (arr_res.ok() ? arr_res.value.size() : 0) << ")\n"
            << "  list<u64>:    " << (list_ok ? "OK" : "FAIL")
            << " (count=" << (list_res.ok() ? list_res.value.size() : 0) << ")\n";

        return chain_ok && str_ok && arr_ok && list_ok;
    }

} // namespace robrun::sdk::tests