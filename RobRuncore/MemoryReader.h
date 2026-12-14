#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace robrun::mem {

    enum class ReadError : uint32_t {
        None = 0,
        NullAddress,
        InvalidSize,
        ReadFailed,
        TranslateFailed,
        BridgeUnavailable
    };

    template <typename T>
    struct Result final {
        T value{};
        ReadError error{ ReadError::None };

        [[nodiscard]] constexpr bool ok() const noexcept {
            return error == ReadError::None;
        }

        [[nodiscard]] constexpr explicit operator bool() const noexcept {
            return ok();
        }

        [[nodiscard]] static constexpr Result success(T val) noexcept(std::is_nothrow_move_constructible_v<T>) {
            return Result{ std::move(val), ReadError::None };
        }

        [[nodiscard]] static constexpr Result fail(ReadError err) noexcept {
            return Result{ T{}, err == ReadError::None ? ReadError::ReadFailed : err };
        }
    };

    class IMemoryReader {
    public:
        virtual ~IMemoryReader() = default;

        [[nodiscard]] virtual ReadError read_bytes(
            uint64_t address,
            std::span<std::byte> destination) const noexcept = 0;

        template <typename T>
        [[nodiscard]] Result<T> read(uint64_t address) const noexcept {
            static_assert(std::is_trivially_copyable_v<T>, "T must be trivially copyable");
            if (address == 0) {
                return Result<T>::fail(ReadError::NullAddress);
            }

            T out{};
            const ReadError err = read_bytes(
                address,
                std::as_writable_bytes(std::span<T, 1>(&out, 1)));
            if (err != ReadError::None) {
                return Result<T>::fail(err);
            }
            return Result<T>::success(out);
        }

        template <typename T>
        [[nodiscard]] Result<std::vector<T>> read_array_raw(
            uint64_t address,
            size_t element_count,
            size_t max_elements = 65536) const {
            static_assert(std::is_trivially_copyable_v<T>, "T must be trivially copyable");
            if (address == 0) {
                return Result<std::vector<T>>::fail(ReadError::NullAddress);
            }
            if (element_count > max_elements) {
                return Result<std::vector<T>>::fail(ReadError::InvalidSize);
            }
            if (element_count == 0) {
                return Result<std::vector<T>>::success(std::vector<T>{});
            }

            std::vector<T> buffer(element_count);
            const ReadError err = read_bytes(
                address,
                std::as_writable_bytes(std::span<T>(buffer)));
            if (err != ReadError::None) {
                return Result<std::vector<T>>::fail(err);
            }
            return Result<std::vector<T>>::success(std::move(buffer));
        }
    };

    class IHypervisorBridge {
    public:
        virtual ~IHypervisorBridge() = default;

        [[nodiscard]] virtual bool is_ready() const noexcept = 0;

        [[nodiscard]] virtual Result<uint64_t> translate_va(
            uint64_t cr3,
            uint64_t virtual_address) const noexcept = 0;

        [[nodiscard]] virtual ReadError read_physical(
            uint64_t physical_address,
            std::span<std::byte> destination) const noexcept = 0;
    };

    class HypervisorMemoryReader final : public IMemoryReader {
    public:
        HypervisorMemoryReader(const IHypervisorBridge& bridge, uint64_t target_cr3) noexcept
            : bridge_(bridge), target_cr3_(target_cr3) {}

        void set_cr3(uint64_t cr3) noexcept { target_cr3_ = cr3; }
        [[nodiscard]] uint64_t cr3() const noexcept { return target_cr3_; }

        [[nodiscard]] ReadError read_bytes(
            uint64_t address,
            std::span<std::byte> destination) const noexcept override {
            if (address == 0) {
                return ReadError::NullAddress;
            }
            if (destination.empty()) {
                return ReadError::None;
            }
            if (!bridge_.is_ready() || target_cr3_ == 0) {
                return ReadError::BridgeUnavailable;
            }

            constexpr uint64_t kPageSize = 0x1000ULL;
            size_t offset = 0;

            while (offset < destination.size()) {
                const uint64_t cur_va = address + static_cast<uint64_t>(offset);
                const uint64_t page_offset = cur_va & (kPageSize - 1ULL);
                const size_t chunk = static_cast<size_t>(
                    (std::min)(
                        static_cast<uint64_t>(destination.size() - offset),
                        kPageSize - page_offset));

                auto pa_res = bridge_.translate_va(target_cr3_, cur_va);
                if (!pa_res.ok() || pa_res.value == 0) {
                    return ReadError::TranslateFailed;
                }

                const ReadError err = bridge_.read_physical(
                    pa_res.value,
                    destination.subspan(offset, chunk));
                if (err != ReadError::None) {
                    return err;
                }

                offset += chunk;
            }

            return ReadError::None;
        }

    private:
        const IHypervisorBridge& bridge_;
        uint64_t target_cr3_{ 0 };
    };

    // Pomocniczy czytnik do lokalnych testow w pamieci tego samego procesu.
    class LocalBufferMemoryReader final : public IMemoryReader {
    public:
        [[nodiscard]] ReadError read_bytes(
            uint64_t address,
            std::span<std::byte> destination) const noexcept override {
            if (address == 0) {
                return ReadError::NullAddress;
            }
            if (destination.empty()) {
                return ReadError::None;
            }

            std::memcpy(
                destination.data(),
                reinterpret_cast<const void*>(static_cast<uintptr_t>(address)),
                destination.size());
            return ReadError::None;
        }
    };

} // namespace robrun::mem