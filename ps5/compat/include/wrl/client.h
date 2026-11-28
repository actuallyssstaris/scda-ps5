#pragma once
// Microsoft::WRL::ComPtr, as much of it as upstream uses
#include <cstddef>
#include <utility>

#include <windows.h>

namespace Microsoft::WRL {

template <typename T>
class ComPtr {
public:
    ComPtr() = default;
    ComPtr(std::nullptr_t) {}
    ComPtr(T* p) : p_(p) { AddRef(); }
    ComPtr(const ComPtr& o) : p_(o.p_) { AddRef(); }
    ComPtr(ComPtr&& o) noexcept : p_(std::exchange(o.p_, nullptr)) {}
    ~ComPtr() { InternalRelease(); }
    ComPtr& operator=(const ComPtr& o) {
        ComPtr(o).Swap(*this);
        return *this;
    }
    ComPtr& operator=(ComPtr&& o) noexcept {
        ComPtr(std::move(o)).Swap(*this);
        return *this;
    }
    ComPtr& operator=(T* p) {
        ComPtr(p).Swap(*this);
        return *this;
    }
    ComPtr& operator=(std::nullptr_t) {
        InternalRelease();
        return *this;
    }

    T* Get() const { return p_; }
    T* operator->() const { return p_; }
    explicit operator bool() const { return p_ != nullptr; }
    T** GetAddressOf() { return &p_; }
    T* const* GetAddressOf() const { return &p_; }
    T** ReleaseAndGetAddressOf() {
        InternalRelease();
        return &p_;
    }
    // as WRL's: &p releases what p held
    T** operator&() { return ReleaseAndGetAddressOf(); }
    void Reset() { InternalRelease(); }
    T* Detach() { return std::exchange(p_, nullptr); }
    void Attach(T* p) {
        InternalRelease();
        p_ = p;
    }
    void Swap(ComPtr& o) { std::swap(p_, o.p_); }
    HRESULT CopyTo(T** out) const {
        AddRef();
        *out = p_;
        return S_OK;
    }

    template <typename U>
    HRESULT As(ComPtr<U>* out) const {
        if (!p_) return E_POINTER;
        return p_->QueryInterface(__uuidof(U), reinterpret_cast<void**>(out->ReleaseAndGetAddressOf()));
    }

    // p.As(&q) with q a ComPtr reaches here: operator& has already released q
    template <typename U>
    HRESULT As(U** out) const {
        if (!p_) return E_POINTER;
        return p_->QueryInterface(__uuidof(U), reinterpret_cast<void**>(out));
    }

    friend bool operator==(const ComPtr& a, std::nullptr_t) { return !a.p_; }
    friend bool operator!=(const ComPtr& a, std::nullptr_t) { return a.p_ != nullptr; }
    friend bool operator==(const ComPtr& a, const ComPtr& b) { return a.p_ == b.p_; }

private:
    void AddRef() const {
        if (p_) p_->AddRef();
    }
    void InternalRelease() {
        if (T* p = std::exchange(p_, nullptr)) p->Release();
    }

    T* p_ = nullptr;
};

}  // namespace Microsoft::WRL
