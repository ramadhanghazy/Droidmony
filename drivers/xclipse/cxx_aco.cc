// Extra C++ runtime helpers needed by Mesa's ACO shader compiler (std::map / std::set red-black tree,
// nothrow new, __cxa_pure_virtual, __throw_invalid_argument) so vulkan.radv.so links against musl libc only.
#include <bits/stl_tree.h>
#include <cstdlib>
#include <new>

extern "C" void __cxa_pure_virtual() { abort(); }

void* operator new(size_t n, const std::nothrow_t&) noexcept { return malloc(n ? n : 1); }
void* operator new[](size_t n, const std::nothrow_t&) noexcept { return malloc(n ? n : 1); }
void operator delete(void* p, const std::nothrow_t&) noexcept { free(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { free(p); }

namespace std {
void __throw_invalid_argument(const char*) { abort(); }

static _Rb_tree_node_base* rb_inc(_Rb_tree_node_base* x) noexcept {
  if (x->_M_right != nullptr) {
    x = x->_M_right;
    while (x->_M_left != nullptr) x = x->_M_left;
  } else {
    _Rb_tree_node_base* y = x->_M_parent;
    while (x == y->_M_right) { x = y; y = y->_M_parent; }
    if (x->_M_right != y) x = y;
  }
  return x;
}

static _Rb_tree_node_base* rb_dec(_Rb_tree_node_base* x) noexcept {
  if (x->_M_color == _S_red && x->_M_parent->_M_parent == x) {
    x = x->_M_right;
  } else if (x->_M_left != nullptr) {
    _Rb_tree_node_base* y = x->_M_left;
    while (y->_M_right != nullptr) y = y->_M_right;
    x = y;
  } else {
    _Rb_tree_node_base* y = x->_M_parent;
    while (x == y->_M_left) { x = y; y = y->_M_parent; }
    x = y;
  }
  return x;
}

_Rb_tree_node_base* _Rb_tree_increment(_Rb_tree_node_base* x) noexcept { return rb_inc(x); }
const _Rb_tree_node_base* _Rb_tree_increment(const _Rb_tree_node_base* x) noexcept { return rb_inc(const_cast<_Rb_tree_node_base*>(x)); }
_Rb_tree_node_base* _Rb_tree_decrement(_Rb_tree_node_base* x) noexcept { return rb_dec(x); }
const _Rb_tree_node_base* _Rb_tree_decrement(const _Rb_tree_node_base* x) noexcept { return rb_dec(const_cast<_Rb_tree_node_base*>(x)); }

static void rb_rot_l(_Rb_tree_node_base* const x, _Rb_tree_node_base*& root) noexcept {
  _Rb_tree_node_base* const y = x->_M_right;
  x->_M_right = y->_M_left;
  if (y->_M_left != nullptr) y->_M_left->_M_parent = x;
  y->_M_parent = x->_M_parent;
  if (x == root) root = y;
  else if (x == x->_M_parent->_M_left) x->_M_parent->_M_left = y;
  else x->_M_parent->_M_right = y;
  y->_M_left = x;
  x->_M_parent = y;
}

static void rb_rot_r(_Rb_tree_node_base* const x, _Rb_tree_node_base*& root) noexcept {
  _Rb_tree_node_base* const y = x->_M_left;
  x->_M_left = y->_M_right;
  if (y->_M_right != nullptr) y->_M_right->_M_parent = x;
  y->_M_parent = x->_M_parent;
  if (x == root) root = y;
  else if (x == x->_M_parent->_M_right) x->_M_parent->_M_right = y;
  else x->_M_parent->_M_left = y;
  y->_M_right = x;
  x->_M_parent = y;
}

void _Rb_tree_insert_and_rebalance(const bool insert_left, _Rb_tree_node_base* x, _Rb_tree_node_base* p, _Rb_tree_node_base& header) noexcept {
  _Rb_tree_node_base*& root = header._M_parent;
  x->_M_parent = p; x->_M_left = nullptr; x->_M_right = nullptr; x->_M_color = _S_red;
  if (insert_left) {
    p->_M_left = x;
    if (p == &header) { header._M_parent = x; header._M_right = x; }
    else if (p == header._M_left) header._M_left = x;
  } else {
    p->_M_right = x;
    if (p == header._M_right) header._M_right = x;
  }
  while (x != root && x->_M_parent->_M_color == _S_red) {
    _Rb_tree_node_base* const xpp = x->_M_parent->_M_parent;
    if (x->_M_parent == xpp->_M_left) {
      _Rb_tree_node_base* const y = xpp->_M_right;
      if (y && y->_M_color == _S_red) {
        x->_M_parent->_M_color = _S_black; y->_M_color = _S_black; xpp->_M_color = _S_red; x = xpp;
      } else {
        if (x == x->_M_parent->_M_right) { x = x->_M_parent; rb_rot_l(x, root); }
        x->_M_parent->_M_color = _S_black; xpp->_M_color = _S_red; rb_rot_r(xpp, root);
      }
    } else {
      _Rb_tree_node_base* const y = xpp->_M_left;
      if (y && y->_M_color == _S_red) {
        x->_M_parent->_M_color = _S_black; y->_M_color = _S_black; xpp->_M_color = _S_red; x = xpp;
      } else {
        if (x == x->_M_parent->_M_left) { x = x->_M_parent; rb_rot_r(x, root); }
        x->_M_parent->_M_color = _S_black; xpp->_M_color = _S_red; rb_rot_l(xpp, root);
      }
    }
  }
  root->_M_color = _S_black;
}

_Rb_tree_node_base* _Rb_tree_rebalance_for_erase(_Rb_tree_node_base* const z, _Rb_tree_node_base& header) noexcept {
  _Rb_tree_node_base*& root = header._M_parent;
  _Rb_tree_node_base*& leftmost = header._M_left;
  _Rb_tree_node_base*& rightmost = header._M_right;
  _Rb_tree_node_base* y = z;
  _Rb_tree_node_base* x = nullptr;
  _Rb_tree_node_base* x_parent = nullptr;

  if (y->_M_left == nullptr) x = y->_M_right;
  else if (y->_M_right == nullptr) x = y->_M_left;
  else { y = y->_M_right; while (y->_M_left != nullptr) y = y->_M_left; x = y->_M_right; }

  if (y != z) {
    z->_M_left->_M_parent = y; y->_M_left = z->_M_left;
    if (y != z->_M_right) {
      x_parent = y->_M_parent;
      if (x) x->_M_parent = y->_M_parent;
      y->_M_parent->_M_left = x;
      y->_M_right = z->_M_right; z->_M_right->_M_parent = y;
    } else x_parent = y;
    if (root == z) root = y;
    else if (z->_M_parent->_M_left == z) z->_M_parent->_M_left = y;
    else z->_M_parent->_M_right = y;
    y->_M_parent = z->_M_parent;
    _Rb_tree_color tmp = y->_M_color; y->_M_color = z->_M_color; z->_M_color = tmp;
    y = z;
  } else {
    x_parent = y->_M_parent;
    if (x) x->_M_parent = y->_M_parent;
    if (root == z) root = x;
    else if (z->_M_parent->_M_left == z) z->_M_parent->_M_left = x;
    else z->_M_parent->_M_right = x;
    if (leftmost == z) leftmost = z->_M_right == nullptr ? z->_M_parent : _Rb_tree_node_base::_S_minimum(x);
    if (rightmost == z) rightmost = z->_M_left == nullptr ? z->_M_parent : _Rb_tree_node_base::_S_maximum(x);
  }

  if (y->_M_color != _S_red) {
    while (x != root && (x == nullptr || x->_M_color == _S_black)) {
      if (x == x_parent->_M_left) {
        _Rb_tree_node_base* w = x_parent->_M_right;
        if (w->_M_color == _S_red) { w->_M_color = _S_black; x_parent->_M_color = _S_red; rb_rot_l(x_parent, root); w = x_parent->_M_right; }
        if ((w->_M_left == nullptr || w->_M_left->_M_color == _S_black) && (w->_M_right == nullptr || w->_M_right->_M_color == _S_black)) {
          w->_M_color = _S_red; x = x_parent; x_parent = x_parent->_M_parent;
        } else {
          if (w->_M_right == nullptr || w->_M_right->_M_color == _S_black) { w->_M_left->_M_color = _S_black; w->_M_color = _S_red; rb_rot_r(w, root); w = x_parent->_M_right; }
          w->_M_color = x_parent->_M_color; x_parent->_M_color = _S_black;
          if (w->_M_right) w->_M_right->_M_color = _S_black;
          rb_rot_l(x_parent, root); break;
        }
      } else {
        _Rb_tree_node_base* w = x_parent->_M_left;
        if (w->_M_color == _S_red) { w->_M_color = _S_black; x_parent->_M_color = _S_red; rb_rot_r(x_parent, root); w = x_parent->_M_left; }
        if ((w->_M_right == nullptr || w->_M_right->_M_color == _S_black) && (w->_M_left == nullptr || w->_M_left->_M_color == _S_black)) {
          w->_M_color = _S_red; x = x_parent; x_parent = x_parent->_M_parent;
        } else {
          if (w->_M_left == nullptr || w->_M_left->_M_color == _S_black) { w->_M_right->_M_color = _S_black; w->_M_color = _S_red; rb_rot_l(w, root); w = x_parent->_M_left; }
          w->_M_color = x_parent->_M_color; x_parent->_M_color = _S_black;
          if (w->_M_left) w->_M_left->_M_color = _S_black;
          rb_rot_r(x_parent, root); break;
        }
      }
    }
    if (x) x->_M_color = _S_black;
  }
  return y;
}
} // namespace std
