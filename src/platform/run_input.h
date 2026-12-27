#pragma once
namespace island::run_input {
// Same coordinate space as FootMovement's post-camera control vector.
// No entity other than the local test rider may consume this input.
inline const void* owner{};
inline float x{}, z{};
inline void release(){owner=nullptr;}
}
