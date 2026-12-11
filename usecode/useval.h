/*
 *  useval.h - Values used in Usecode interpreter.
 *
 *  Copyright (C) 1999  Jeffrey S. Freedman
 *  Copyright (C) 2000-2022  The Exult Team
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */

 #ifndef USEVAL_H
#define USEVAL_H 1

#include "databuf.h"
#include "objs.h"

#include <cassert>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <new>
#include <string>    // STL string
#include <type_traits>
#include <utility>
#include <vector>    // STL container

class Usecode_class_symbol;

/*
 *  A value that we store can be an integer, string, or array.
 */
class Usecode_value {
public:
	enum Val_type {    // The types:
		int_type       = 0,
		string_type    = 1,    // Allocated string.
		array_type     = 2,
		pointer_type   = 3,
		class_sym_type = 4,    // ->Usecode_class_symbol
		class_obj_type = 5     // An 'array_type' for a class obj.
	};

	using Usecode_vector = std::vector<Usecode_value>;

private:
	// Every copy of a class object shares elems, so it stays valid until the
	// last copy is gone. class_delete() empties it, which all copies then see.
	struct ClassRef {
		std::shared_ptr<Usecode_vector> elems;
	};

	Val_type type = int_type;    // Type stored here.

	union {
		long                  intval;
		std::string           strval;
		Usecode_vector        arrayval;
		Game_object_shared    ptrval;
		Usecode_class_symbol* clssym;
		ClassRef              clsrefval;
	};    // Anonymous union member

	bool undefined = true;

	template <typename Op>
	Usecode_value& operate(const Usecode_value& v2);

	void destroy() noexcept {
		switch (type) {
		case int_type:
			// Note: this can go away in c++20 or later.
			using Long = long;
			intval.~Long();
			break;
		case array_type:
			arrayval.~Usecode_vector();
			break;
		case string_type:
			using std::string;
			strval.~string();
			break;
		case pointer_type:
			ptrval.~Game_object_shared();
			break;
		case class_sym_type:
			// Note: this can go away in c++20 or later.
			using Sym = Usecode_class_symbol*;
			clssym.~Sym();
			break;
		case class_obj_type:
			// Note: this can go away in c++20 or later.
			clsrefval.~ClassRef();
			break;
		default:
			break;
		}
	}

	template <typename T, typename... U>
	void construct(T& var, U&&... newval) {
		if constexpr (std::is_aggregate_v<T>) {
			new (&var) T{std::forward<U>(newval)...};
		} else {
			new (&var) T(std::forward<U>(newval)...);
		}
	}

	template <typename T, typename U>
	void replace(T& var, U&& newval, Val_type newtype, bool newundefined = false) {
		if (type == newtype) {
			var = std::forward<U>(newval);
		} else {
			destroy();
			type = newtype;
			construct(var, std::forward<U>(newval));
		}
		undefined = newundefined;
	}

	template <typename T, typename U>
	void replaceFrom(T var, U&& newval, Val_type newtype) {
		const bool newundefined = newval.undefined;
		replace(this->*var, std::forward<U>(newval).*var, newtype, newundefined);
	}

	template <typename T>
	void copy_internal(T&& v2) noexcept(std::is_rvalue_reference<T>::value) {
		const Val_type newtype = v2.type;
		switch (newtype) {
		case int_type:
			replaceFrom(&Usecode_value::intval, std::forward<T>(v2), newtype);
			break;
		case pointer_type:
			replaceFrom(&Usecode_value::ptrval, std::forward<T>(v2), newtype);
			break;
		case string_type:
			replaceFrom(&Usecode_value::strval, std::forward<T>(v2), newtype);
			break;
		case array_type:
			replaceFrom(&Usecode_value::arrayval, std::forward<T>(v2), newtype);
			break;
		case class_sym_type:
			replaceFrom(&Usecode_value::clssym, std::forward<T>(v2), newtype);
			break;
		case class_obj_type:
			// Always a copy: a moved-from value must keep a valid elems.
			replaceFrom(&Usecode_value::clsrefval, std::as_const(v2), newtype);
			break;
		}
	}

public:
	using iterator       = Usecode_vector::iterator;
	using const_iterator = Usecode_vector::const_iterator;

	Usecode_value() : intval(0) {}

	explicit Usecode_value(int ival) : intval(ival), undefined(false) {}

	explicit Usecode_value(const std::string& s) : type(string_type), strval(s), undefined(false) {}

	explicit Usecode_value(std::string&& s) noexcept : type(string_type), strval(std::move(s)), undefined(false) {}

	// Create array with 1st element.
	Usecode_value(int size, Usecode_value* elem0) : type(array_type), arrayval(size), undefined(false) {
		if (elem0) {
			arrayval[0] = *elem0;
		}
	}

	explicit Usecode_value(Game_object* ptr)
			: type(pointer_type), ptrval(ptr != nullptr ? ptr->shared_from_this() : Game_object_shared()), undefined(false) {}

	explicit Usecode_value(Game_object_shared ptr) : type(pointer_type), ptrval(std::move(ptr)), undefined(false) {}

	explicit Usecode_value(Usecode_class_symbol* ptr) : type(class_sym_type), clssym(ptr), undefined(false) {}

	~Usecode_value();

	// v2 can be inside this value: UC_LOOPTOP stores an element of the array
	// into the array's own slot when the loop variable is that slot. Copying
	// destroys the old contents first, so take v2 out of them beforehand.
	bool may_contain_values() const noexcept {
		return type == array_type || type == class_obj_type;
	}

	Usecode_value& operator=(const Usecode_value& v2) {
		if (&v2 != this) {
			if (may_contain_values()) {
				Usecode_value tmp(v2);
				copy_internal(std::move(tmp));
			} else {
				copy_internal(v2);
			}
		}
		return *this;
	}

	Usecode_value& operator=(Usecode_value&& v2) noexcept {
		if (may_contain_values()) {
			Usecode_value tmp(std::move(v2));
			copy_internal(std::move(tmp));
		} else {
			copy_internal(std::move(v2));
		}
		return *this;
	}

	Usecode_value& operator=(int val) noexcept {
		replace(intval, val, int_type);
		return *this;
	}

	Usecode_value& operator=(const std::string& str) {
		replace(strval, str, string_type);
		return *this;
	}

	Usecode_value& operator=(std::string&& str) noexcept {
		replace(strval, std::move(str), string_type);
		return *this;
	}

	Usecode_value& operator=(Game_object* ptr) noexcept {
		replace(ptrval, ptr != nullptr ? ptr->shared_from_this() : Game_object_shared(), pointer_type);
		return *this;
	}

	Usecode_value& operator=(Game_object_shared ptr) noexcept {
		replace(ptrval, std::move(ptr), pointer_type);
		return *this;
	}

	Usecode_value& operator=(Usecode_class_symbol* ptr) noexcept {
		replace(clssym, ptr, class_sym_type);
		return *this;
	}

	// Copy ctor.
	Usecode_value(const Usecode_value& v2) {
		*this = v2;
	}

	// Move ctor.
	Usecode_value(Usecode_value&& v2) noexcept {
		*this = std::move(v2);
	}

	Usecode_value& operator+=(const Usecode_value& v2);
	Usecode_value& operator-=(const Usecode_value& v2);
	Usecode_value& operator*=(const Usecode_value& v2);
	Usecode_value& operator/=(const Usecode_value& v2);
	Usecode_value& operator%=(const Usecode_value& v2);

	void push_back(int i) {
		arrayval.emplace_back(i);
	}

	// Comparator.
	bool operator==(const Usecode_value& v2) const;

	bool operator!=(const Usecode_value& v2) const {
		return !(*this == v2);
	}

	Val_type get_type() const {
		return type;
	}

	size_t get_array_size() const {    // Get size of array.
		return (type == array_type) ? arrayval.size() : 0;
	}

	bool is_array() const {
		return type == array_type;
	}

	bool is_int() const {
		return type == int_type;
	}

	bool is_ptr() const {
		return type == pointer_type;
	}

	long get_int_value() const {    // Get integer value.
#ifdef DEBUG
		if (type == pointer_type || (type == int_type && (intval > 0x10000 || intval < -0x10000))) {
			std::cerr << "Probable attempt at getting int value of pointer!!" << std::endl;
		}
#endif
		return (type == int_type) ? intval : 0;
	}

	Game_object* get_ptr_value() const {    // Get pointer value.
		return (type == pointer_type) ? ptrval.get() : nullptr;
	}

	// Get string value.
	const char* get_str_value() const {
		static const char* emptystr = "";
		return (type == string_type) ? strval.c_str()
									 : ((undefined || (type == array_type && arrayval.empty())) ? emptystr : nullptr);
	}

	long need_int_value() const {
		// Convert strings.
		const char* str = get_str_value();
		return str ? std::atoi(str)
				   : ((type == array_type && get_array_size())
							  ? arrayval[0].need_int_value()
							  // Pointer = ref.
							  : (type == pointer_type ? (reinterpret_cast<uintptr>(ptrval.get()) & 0x7ffffff) : get_int_value()));
	}

	// Add array element. (No checking!)
	void put_elem(int i, Usecode_value& val) {
		arrayval[i] = val;
	}

	// Get an array element.
	Usecode_value& get_elem(int i) {
		static Usecode_value zval(0);
		return (type == array_type) ? arrayval[i] : zval;
	}

	// Get an array element.
	const Usecode_value& get_elem(int i) const {
		static const Usecode_value zval(0);
		return (type == array_type) ? arrayval[i] : zval;
	}

	Usecode_value& operator[](int i) {
		assert(type == array_type);
		return arrayval[i];
	}

	const Usecode_value& operator[](int i) const {
		assert(type == array_type);
		return arrayval[i];
	}

	// Get array elem. 0, or this.
	Usecode_value& get_elem0() {
		static Usecode_value zval(0);
		return (type == array_type) ? (get_array_size() ? arrayval[0] : zval) : *this;
	}

	// Get array elem. 0, or this.
	const Usecode_value& get_elem0() const {
		static const Usecode_value zval(0);
		return (type == array_type) ? (get_array_size() ? arrayval[0] : zval) : *this;
	}

	iterator begin() {
		if (type != array_type) {
			// Maybe make this an error?
			return {};
		}
		return arrayval.begin();
	}

	const_iterator begin() const {
		if (type != array_type) {
			// Maybe make this an error?
			return {};
		}
		return arrayval.cbegin();
	}

	const_iterator cbegin() const {
		if (type != array_type) {
			// Maybe make this an error?
			return {};
		}
		return arrayval.cbegin();
	}

	iterator end() {
		if (type != array_type) {
			// Maybe make this an error?
			return {};
		}
		return arrayval.end();
	}

	const_iterator end() const {
		if (type != array_type) {
			// Maybe make this an error?
			return {};
		}
		return arrayval.cend();
	}

	const_iterator cend() const {
		if (type != array_type) {
			// Maybe make this an error?
			return {};
		}
		return arrayval.cend();
	}

	void steal_array(Usecode_value& v2);

	bool is_false() const {    // Represents a FALSE value?
		switch (type) {
		case int_type:
			return intval == 0;
		case pointer_type:
			return ptrval == nullptr;
		case array_type:
			return arrayval.empty();
		default:
			return false;
		}
	}

	bool is_true() const {
		return !is_false();
	}

	bool is_undefined() const {
		return undefined;
	}

	int resize(int new_size);    // Resize array.
	// Look in array for given value.
	int find_elem(const Usecode_value& val);
	// Concat. to end of this array.
	Usecode_value& concat(Usecode_value& val2);
	void           append(int* vals, int cnt);    // Append integer values.
	// Add value(s) to an array.
	int  add_values(int index, Usecode_value& val2);
	void print(std::ostream& out, bool shortformat = false) const;    // Print in ASCII.
	// Save/restore.
	bool save(ODataSource* out);
	bool restore(IDataSource* in);
	// Class objects.
	void class_new(Usecode_class_symbol* cls, int nvars);
	void class_delete();

	Usecode_value& nth_class_var(int n) {
		// Note:  Elem. 0 is the ->class.
		static Usecode_value zval(0);
		return (n >= 0 && n < get_class_var_count()) ? (*clsrefval.elems)[n + 1] : zval;
	}

	int get_class_var_count() const {
		// Note:  Elem. 0 is the ->class.  A deleted object has no elements.
		return (type == class_obj_type && !clsrefval.elems->empty()) ? static_cast<int>(clsrefval.elems->size()) - 1 : 0;
	}

	// Null for a deleted object, or a saved one with no class in elem. 0.
	static Usecode_class_symbol* class_of(const Usecode_vector& elems) {
		return (!elems.empty() && elems.front().type == class_sym_type) ? elems.front().clssym : nullptr;
	}

	Usecode_class_symbol* get_class_ptr() const {
		return type == class_obj_type ? class_of(*clsrefval.elems) : nullptr;
	}
};

inline Usecode_value operator+(Usecode_value v1, const Usecode_value& v2) {
	return v1 += v2;
}

inline Usecode_value operator-(Usecode_value v1, const Usecode_value& v2) {
	return v1 -= v2;
}

inline Usecode_value operator*(Usecode_value v1, const Usecode_value& v2) {
	return v1 *= v2;
}

inline Usecode_value operator/(Usecode_value v1, const Usecode_value& v2) {
	return v1 /= v2;
}

inline Usecode_value operator%(Usecode_value v1, const Usecode_value& v2) {
	return v1 %= v2;
}

std::ostream& operator<<(std::ostream& out, Usecode_value& val);

#endif
