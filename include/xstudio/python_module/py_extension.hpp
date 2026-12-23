// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <type_traits>

#include <caf/all.hpp>
#include <caf/config.hpp>
#include <caf/io/all.hpp>

#define PYBIND11_DETAILED_ERROR_MESSAGES

CAF_PUSH_WARNINGS
#include "pybind11_json/pybind11_json.hpp"
#include <pybind11/operators.h>
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/stl_bind.h>
#include <pybind11/complex.h>
#include <pybind11/functional.h>
#include <pybind11/chrono.h>
CAF_POP_WARNINGS

/* The xstudio python bindings convert between python objects and CAF messages
using 'bindings' - one per C++ type that can travel in a message. The bindings
for the core types live in the 'xstudio.core' extension module. This header
holds the binding types, and the means for *other* python extension modules
(for example 'xstudio.timeline_core') to add their own message types to the
binding registry owned by 'xstudio.core'. */

namespace caf::python {

namespace py = pybind11;

class binding {
  public:
    binding(std::string py_name, bool builtin_type)
        : python_name_(std::move(py_name)), builtin_(builtin_type) {
        // nop
    }

    virtual ~binding() {
        // nop
    }

    inline void docstring(std::string x) { docstring_ = std::move(x); }

    inline const std::string &docstring() const { return docstring_; }

    inline const std::string &python_name() const { return python_name_; }

    inline bool builtin() const { return builtin_; }

    virtual void append(message_builder &xs, py::handle x) const = 0;

  private:
    std::string python_name_;
    std::string docstring_;
    bool builtin_;
};

class py_binding : public binding {
  public:
    py_binding(std::string name) : binding(name, true) {
        // nop
    }
};

template <class T> class default_py_binding : public py_binding {
  public:
    using py_binding::py_binding;

    void append(message_builder &xs, py::handle x) const override { xs.append(x.cast<T>()); }
};

class cpp_binding : public binding {
  public:
    using binding::binding;

    virtual py::object to_object(const message &xs, size_t pos) const = 0;
};

template <class T> class default_cpp_binding : public cpp_binding {
  public:
    using cpp_binding::cpp_binding;

    void append(message_builder &xs, py::handle x) const override { xs.append(x.cast<T>()); }

    py::object to_object(const message &xs, size_t pos) const override {
        return py::cast(xs.get_as<T>(pos));
    }
};

using binding_ptr     = std::unique_ptr<binding>;
using py_binding_ptr  = std::unique_ptr<py_binding>;
using cpp_binding_ptr = std::unique_ptr<cpp_binding>;

template <typename T> class has_register_struct {
  private:
    template <typename U>
    static auto test(U *x) -> decltype(register_class(
        x, std::declval<py::module &>(), std::declval<const std::string &>()));

    static auto test(...) -> std::false_type;

    using type = decltype(test(static_cast<T *>(nullptr)));

  public:
    static constexpr bool value = std::is_same<type, void>::value;
};

template <class T> class has_to_string {
  private:
    template <class U> static auto test(U *x) -> decltype(to_string(*x));

    static auto test(...) -> void;

    using type = decltype(test(static_cast<T *>(nullptr)));

  public:
    static constexpr bool value = std::is_same<type, std::string>::value;
};


template <class T> class has_register_class {
  private:
    template <class U>
    static auto test(U *x) -> decltype(register_class(
        x, std::declval<py::module &>(), std::declval<const std::string &>()));

    static auto test(...) -> std::false_type;

    using type = decltype(test(static_cast<T *>(nullptr)));

  public:
    static constexpr bool value = std::is_same<type, void>::value;
};

template <class T>
typename std::enable_if<has_register_class<T>::value>::type
default_python_class_init(py::module &m, const std::string &name) {
    register_class(static_cast<T *>(nullptr), m, name);
}

template <class T>
typename std::enable_if<
    !has_register_class<T>::value && !has_register_struct<T>::value &&
    has_to_string<T>::value>::type
default_python_class_init(py::module &m, const std::string &name) {
    auto str_impl = [](const T &x) { return to_string(x); };
    py::class_<T>(m, name.c_str()).def("__str__", str_impl);
}

template <class T>
typename std::enable_if<!has_register_class<T>::value && !has_to_string<T>::value>::type
default_python_class_init(py::module &m, const std::string &name) {
    py::class_<T>(m, name.c_str());
}

/* Plain C-style interface to the binding registry of the xstudio.core module,
passed between extension modules as a pybind11 capsule so that no C++ objects
other than the bindings themselves cross the module boundary. */
struct py_binding_registry_api {
    void *registry;
    // takes ownership of 'binding'
    void (*add)(
        void *registry, const char *python_name, const char *portable_name, cpp_binding *binding);
};

inline constexpr const char *k_binding_registry_module  = "xstudio.core.__pybind_xstudio";
inline constexpr const char *k_binding_registry_attr    = "_binding_registry";
inline constexpr const char *k_binding_registry_capsule = "xstudio.python_binding_registry";

/* Registers the C++ type 'T' as a message type that can be converted to/from
python. This is the equivalent of py_config::add_message_type for extension
modules. 'm' is the extension module that is being initialised: its '__name__'
prefixes the python type name, matching the type names pybind11 gives to the
classes registered into 'm'. */
template <class T>
void add_extension_message_type(
    py::module_ &m,
    const std::string &py_name,
    const std::string &portable_name,
    std::function<void(py::module &, const std::string &)> reg = &default_python_class_init<T>) {

    auto core = py::module_::import(k_binding_registry_module);
    auto api  = static_cast<py_binding_registry_api *>(
        py::reinterpret_borrow<py::capsule>(core.attr(k_binding_registry_attr))
            .get_pointer());

    if (reg)
        reg(m, py_name);

    const auto full_name = m.attr("__name__").cast<std::string>() + "." + py_name;
    api->add(
        api->registry,
        full_name.c_str(),
        portable_name.c_str(),
        new default_cpp_binding<T>(full_name, reg != nullptr));
}

} // namespace caf::python
