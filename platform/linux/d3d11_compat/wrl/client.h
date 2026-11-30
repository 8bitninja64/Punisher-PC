#pragma once
// Linux (DXVK-native): the part of Microsoft::WRL::ComPtr the D3D11 renderer
// uses. Same semantics: AddRef on copy, Release on reset/destruction.
#include <windows.h>
#include <utility>

namespace Microsoft {
namespace WRL {
template <typename T> class ComPtr;
// What &comptr yields, as in WRL: converts to ComPtr<T>* or to T** (releasing first).
template <typename T> class ComPtrRef {
public:
    explicit ComPtrRef(ComPtr<T> *p) noexcept : p_(p) {}
    operator ComPtr<T> *() const noexcept { return p_; }
    operator T **() const noexcept { return p_->ReleaseAndGetAddressOf(); }
    operator void **() const noexcept { return reinterpret_cast<void **>(p_->ReleaseAndGetAddressOf()); }
    T *operator*() const noexcept { return p_->Get(); }
    T **ReleaseAndGetAddressOf() const noexcept { return p_->ReleaseAndGetAddressOf(); }
private:
    ComPtr<T> *p_;
};
template <typename T> class ComPtr {
public:
    using InterfaceType = T;
    ComPtr() noexcept = default;
    ComPtr(std::nullptr_t) noexcept {}
    ComPtr(T *p) noexcept : ptr_(p) { add(); }
    ComPtr(const ComPtr &o) noexcept : ptr_(o.ptr_) { add(); }
    template <typename U> ComPtr(const ComPtr<U> &o) noexcept : ptr_(o.Get()) { add(); }
    ComPtr(ComPtr &&o) noexcept : ptr_(o.ptr_) { o.ptr_ = nullptr; }
    ~ComPtr() { release(); }
    ComPtr &operator=(const ComPtr &o) noexcept { if (ptr_ != o.ptr_) { ComPtr(o).Swap(*this); } return *this; }
    ComPtr &operator=(ComPtr &&o) noexcept { if (this != &o) { release(); ptr_ = o.ptr_; o.ptr_ = nullptr; } return *this; }
    ComPtr &operator=(T *p) noexcept { if (ptr_ != p) { ComPtr(p).Swap(*this); } return *this; }
    ComPtr &operator=(std::nullptr_t) noexcept { release(); return *this; }
    void Swap(ComPtr &o) noexcept { std::swap(ptr_, o.ptr_); }
    T *Get() const noexcept { return ptr_; }
    T *operator->() const noexcept { return ptr_; }
    explicit operator bool() const noexcept { return ptr_ != nullptr; }
    T **GetAddressOf() noexcept { return &ptr_; }
    T *const *GetAddressOf() const noexcept { return &ptr_; }
    T **ReleaseAndGetAddressOf() noexcept { release(); return &ptr_; }
    ComPtrRef<T> operator&() noexcept { return ComPtrRef<T>(this); }
    unsigned long Reset() noexcept { unsigned long r = 0; if (ptr_) { T *p = ptr_; ptr_ = nullptr; r = p->Release(); } return r; }
    void Attach(T *p) noexcept { release(); ptr_ = p; }
    T *Detach() noexcept { T *p = ptr_; ptr_ = nullptr; return p; }
    template <typename U> HRESULT As(ComPtr<U> *out) const noexcept {
        return ptr_->QueryInterface(__uuidof(U), reinterpret_cast<void **>(out->ReleaseAndGetAddressOf()));
    }
    template <typename U> HRESULT As(ComPtrRef<U> out) const noexcept { return As(static_cast<ComPtr<U> *>(out)); }
    HRESULT CopyTo(T **out) const noexcept { add(); *out = ptr_; return S_OK; }
private:
    void add() const noexcept { if (ptr_) ptr_->AddRef(); }
    void release() noexcept { if (ptr_) { T *p = ptr_; ptr_ = nullptr; p->Release(); } }
    T *ptr_ = nullptr;
};
template <typename T, typename U> bool operator==(const ComPtr<T> &a, const ComPtr<U> &b) { return a.Get() == b.Get(); }
template <typename T> bool operator==(const ComPtr<T> &a, std::nullptr_t) { return !a.Get(); }
template <typename T> bool operator!=(const ComPtr<T> &a, std::nullptr_t) { return a.Get() != nullptr; }
}  // namespace WRL
}  // namespace Microsoft

// DXVK's IID_PPV_ARGS takes a T** only; as on Windows, &comptr works too.
namespace punisher_wrl {
template <typename T> void **ppv(T **p) { (void)static_cast<IUnknown *>(*p); return reinterpret_cast<void **>(p); }
template <typename T> void **ppv(Microsoft::WRL::ComPtrRef<T> r) { return reinterpret_cast<void **>(r.ReleaseAndGetAddressOf()); }
}
#undef IID_PPV_ARGS
#define IID_PPV_ARGS(ppType) __uuidof(decltype(**(ppType))), punisher_wrl::ppv(ppType)
