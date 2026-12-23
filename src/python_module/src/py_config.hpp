// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "xstudio/python_module/py_extension.hpp"

namespace caf::python {

/* Holds the bindings for message types that are provided by python extension
modules other than xstudio.core (e.g. xstudio.timeline_core). There is one
instance per process, owned by the xstudio.core module. */
class py_extension_registry {
  public:
    static py_extension_registry &instance();

    void add(const std::string &python_name, const std::string &portable_name, cpp_binding *b) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto &owned = bindings_[python_name];
        owned.reset(b);
        by_python_name_[python_name]     = b;
        by_portable_name_[portable_name] = b;
    }

    const binding *find(const std::string &python_name) const {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = by_python_name_.find(python_name);
        return it == by_python_name_.end() ? nullptr : it->second;
    }

    const cpp_binding *find_portable(const std::string &portable_name) const {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = by_portable_name_.find(portable_name);
        return it == by_portable_name_.end() ? nullptr : it->second;
    }

  private:
    mutable std::mutex mutex_;
    std::unordered_map<std::string, cpp_binding_ptr> bindings_;
    std::unordered_map<std::string, cpp_binding *> by_python_name_;
    std::unordered_map<std::string, cpp_binding *> by_portable_name_;
};

class py_config : public caf::actor_system_config {
  public:
    std::string pre_run;

    using register_fun = std::function<void(py::module &, const std::string &)>;

    py_config(int argc = 0, char **argv = nullptr) {
        auto i = parse(argc, argv);

        add_types();

        add_atoms();
        add_messages();

        load<caf::io::middleman>();
    }

    template <class T>
    py_config &
    add_message_type(std::string name, register_fun reg = &default_python_class_init<T>) {
        return add_message_type<T>(name, name, reg);
    }


    template <class T>
    py_config &add_message_type(
        std::string pyname,
        std::string name,
        register_fun reg = &default_python_class_init<T>) {
        add_cpp<T>(pyname, name, std::move(reg));
        // actor_system_config::add_message_type<T>(std::move(name));
        return *this;
    }

    void py_init(py::module &x) const {
        for (auto &f : register_funs_)
            f(x);
    }

    std::string full_pre_run_script() const {
        return pre_run; // init_script + pre_run;
    }

    const std::unordered_map<std::string, binding *> &bindings() const { return bindings_; }

    const std::unordered_map<std::string, cpp_binding *> &portable_bindings() const {
        return portable_bindings_;
    }

    const std::unordered_map<std::string, cpp_binding_ptr> &cpp_bindings() const {
        return cpp_bindings_;
    }

    // Look-ups that also cover the types registered by extension modules
    const binding *find_binding(const std::string &python_name) const {
        auto it = bindings_.find(python_name);
        if (it != bindings_.end())
            return it->second;
        return py_extension_registry::instance().find(python_name);
    }

    const cpp_binding *find_portable_binding(const std::string &portable_name) const {
        auto it = portable_bindings_.find(portable_name);
        if (it != portable_bindings_.end())
            return it->second;
        return py_extension_registry::instance().find_portable(portable_name);
    }

  private:
    void add_atoms();
    void add_types();
    void add_messages();

    class int_py_binding : public py_binding {
      public:
        using py_binding::py_binding;
        void append(message_builder &xs, py::handle x) const override {
            // Awkward! PyBind chucks an error if you try to cast a python int
            // (which is actually a long or long long) to a C int if the python
            // int value > INT_MAX.
            int64_t a = PyLong_AsLong(x.ptr());
            int b     = int(a);
            if (a != int64_t(b)) {
                xs.append(a);
            } else {
                xs.append(b);
            }
        }
    };

    void add_int_py() {
        auto ptr = new int_py_binding("int");
        py_bindings_.emplace("int", py_binding_ptr{ptr});
        bindings_.emplace(std::move("int"), ptr);
    }

    template <class T> void add_py(std::string name) {
        auto ptr = new default_py_binding<T>(name);
        py_bindings_.emplace(name, py_binding_ptr{ptr});
        bindings_.emplace(std::move(name), ptr);
    }
    template <class T>
    void add_cpp(
        std::string py_name,
        std::string cpp_name,
        const register_fun &reg = &default_python_class_init<T>) {
        if (reg)
            register_funs_.push_back([=](py::module &m) { reg(m, py_name); });
        auto ptr = new default_cpp_binding<T>(py_name, reg != nullptr);
        // all type names are prefix with "CAF."
        py_name.insert(0, "xstudio.core.__pybind_xstudio.");
        cpp_bindings_.emplace(py_name, cpp_binding_ptr{ptr});
        bindings_.emplace(std::move(py_name), ptr);
        portable_bindings_.emplace(std::move(cpp_name), ptr);
    }


    template <class T> void add_cpp(std::string name) { add_cpp<T>(name, name); }

  private:
    std::unordered_map<std::string, cpp_binding *> portable_bindings_;
    std::unordered_map<std::string, binding *> bindings_;
    std::unordered_map<std::string, cpp_binding_ptr> cpp_bindings_;
    std::unordered_map<std::string, py_binding_ptr> py_bindings_;

    std::vector<std::function<void(py::module &)>> register_funs_;
};
} // namespace caf::python
