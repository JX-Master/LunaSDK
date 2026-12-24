/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
* 
* @file TypeInfo.hpp
* @author JXMaster
* @date 2022/5/14
* @brief APIs to fetch type informations from `typeinfo_t`.
*/
#pragma once
#include "TypeInfo.hpp"
#include "Variant.hpp"
#include "Array.hpp"

namespace Luna
{
    //! @addtogroup RuntimeType
    //! @{

    //! Checks whether one type is a primitive type.
    //! @param[in] type The type object to check.
    //! @return Returns `true` if the specified type is a primitive type.
    //! Returns `false` otherwise.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API bool is_primitive_type(typeinfo_t type);
    //! Checks whether one type is a structure type.
    //! @param[in] type The type object to check.
    //! @return Returns `true` if the specified type is a structure type.
    //! Returns `false` otherwise.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API bool is_struct_type(typeinfo_t type);
    //! Checks whether one type is an enumeration type.
    //! @param[in] type The type object to check.
    //! @return Returns `true` if the specified type is an enumeration type.
    //! Returns `false` otherwise.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API bool is_enum_type(typeinfo_t type);
    //! Checks whether one type is a generic structure type.
    //! @param[in] type The type object to check.
    //! @return Returns `true` if the specified type is a generic structure type.
    //! Returns `false` otherwise.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API bool is_generic_struct_type(typeinfo_t type);
    //! Checks whether one type is a generic instanced structure type.
    //! @param[in] type The type object to check.
    //! @return Returns `true` if the specified type is a generic instanced structure type.
    //! Returns `false` otherwise.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API bool is_generic_struct_instanced_type(typeinfo_t type);

    //! Gets one type by its name.
    //! @param[in] name The name of the type.
    //! @param[in] alias The alias name of the type.
    //! @return Returns the type object that matches the name.
    //! Returns `nullptr` if no such type is found.
    LUNA_RUNTIME_API typeinfo_t get_type_by_name(const Name& name, const Name& alias = Name());
    //! Gets the name of the specified type.
    //! @param[in] type The type object.
    //! @param[out] alias If not `nullptr`, returns the alias of the type.
    //! @return Returns the name of the specified type.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API Name get_type_name(typeinfo_t type, Name* alias = nullptr);
    //! Gets the GUID of the specified type.
    //! @param[in] type The type object.
    //! @return Returns the GUID of the specified type.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API Guid get_type_guid(typeinfo_t type);
    //! Gets the size of the specified type.
    //! @param[in] type The type object.
    //! @return Returns the size of the specified type in bytes.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API usize get_type_size(typeinfo_t type);
    //! Gets the alignment requirement of the specified type.
    //! @param[in] type The type object.
    //! @return Returns the alignment requirement of the specified type in bytes.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API usize get_type_alignment(typeinfo_t type);
    //! Gets user defined private data for the specified type.
    //! @param[in] type The type object.
    //! @param[in] data_guid The GUID of the private data to check.
    //! @return Returns one pointer to the private data. Returns `nullptr` if such data does not exist.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API void* get_type_private_data(typeinfo_t type, const Guid& data_guid);
    //! Sets user defined private data for the specified type.
    //! @param[in] type The type object.
    //! @param[in] data_guid The GUID of the private data. If one data with this GUID already exists, the original data
    //! will be deleted and replaced by one new data.
    //! @param[in] data_size The size of the data in bytes.
    //! @param[in] data_alignment The alignment requirement of the data in bytes. Specify `0` to use the default alignment, 
    //! which is @ref MAX_ALIGN.
    //! @param[in] data_dtor One optional callback function that will be called when the data is going to be freed if specified.
    //! @return Returns one pointer to the memory that contains the private data.
    //! The memory is uninitialized when this function returns.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API void* set_type_private_data(typeinfo_t type, const Guid& data_guid, usize data_size, usize data_alignment = 0, void(*data_dtor)(void*) = nullptr);

    //! Checks whether one type is a trivially constructable type.
    //! @details One type is trivially constructable if:
    //! 1. It is a primitive or enumeration type, or
    //! 2. It is a structure or generic structure instanced type without user-provided constructor function, and 
    //! all properties of the type are trivially constructable.
    //! @param[in] type The type object.
    //! @return Returns `true` if the specified type is a trivially constructable type. 
    //! Returns `false` otherwise.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API bool is_type_trivially_constructable(typeinfo_t type);
    //! Checks whether one type is a trivially destructable type.
    //! @details One type is trivially destructable if:
    //! 1. It is a primitive or enumeration type, or
    //! 2. It is a structure or generic structure instanced type without user-provided destructor function, and 
    //! all properties of the type are trivially destructable.
    //! @param[in] type The type object.
    //! @return Returns `true` if the specified type is a trivially destructable type. 
    //! Returns `false` otherwise.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API bool is_type_trivially_destructable(typeinfo_t type);
    //! Checks whether one type is a trivially copy constructable type.
    //! @details One type is trivially copy constructable if:
    //! 1. It is a primitive or enumeration type, or
    //! 2. It is a structure or generic structure instanced type without user-provided copy constructor function, and 
    //! all properties of the type are trivially copy constructable.
    //! @param[in] type The type object.
    //! @return Returns `true` if the specified type is a trivially copy constructable type. 
    //! Returns `false` otherwise.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API bool is_type_trivially_copy_constructable(typeinfo_t type);
    //! Checks whether one type can be copy constructed.
    //! @param[in] type The type object.
    //! @return Returns `true` if @ref copy_construct_type can be used for this type.
    //! Returns `false` if copy construction is disabled for this type.
    LUNA_RUNTIME_API bool is_type_copy_constructable(typeinfo_t type);
    //! Checks whether one type is a trivially move constructable type.
    //! @details One type is trivially move constructable if:
    //! 1. It is a primitive or enumeration type, or
    //! 2. It is a structure or generic structure instanced type without user-provided move constructor function, and 
    //! all properties of the type are trivially move constructable.
    //! @param[in] type The type object.
    //! @return Returns `true` if the specified type is a trivially move constructable type. 
    //! Returns `false` otherwise.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API bool is_type_trivially_move_constructable(typeinfo_t type);
    //! Checks whether one type can be move constructed.
    //! @param[in] type The type object.
    //! @return Returns `true` if @ref move_construct_type can be used for this type.
    //! Returns `false` if move construction is disabled for this type.
    LUNA_RUNTIME_API bool is_type_move_constructable(typeinfo_t type);
    //! Checks whether one type is a trivially copy assignable type.
    //! @details One type is trivially copy assignable if:
    //! 1. It is a primitive or enumeration type, or
    //! 2. It is a structure or generic structure instanced type without user-provided copy assignment function, and 
    //! all properties of the type are trivially copy assignable.
    //! @param[in] type The type object.
    //! @return Returns `true` if the specified type is a trivially copy assignable type. 
    //! Returns `false` otherwise.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API bool is_type_trivially_copy_assignable(typeinfo_t type);
    //! Checks whether one type can be copy assigned.
    //! @param[in] type The type object.
    //! @return Returns `true` if @ref copy_assign_type can be used for this type.
    //! Returns `false` if copy assignment is disabled for this type.
    LUNA_RUNTIME_API bool is_type_copy_assignable(typeinfo_t type);
    //! Checks whether one type is a trivially move assignable type.
    //! @details One type is trivially move assignable if:
    //! 1. It is a primitive or enumeration type, or
    //! 2. It is a structure or generic structure instanced type without user-provided move assignment function, and 
    //! all properties of the type are trivially move assignable.
    //! @param[in] type The type object.
    //! @return Returns `true` if the specified type is a trivially move assignable type. 
    //! Returns `false` otherwise.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API bool is_type_trivially_move_assignable(typeinfo_t type);
    //! Checks whether one type can be move assigned.
    //! @param[in] type The type object.
    //! @return Returns `true` if @ref move_assign_type can be used for this type.
    //! Returns `false` if move assignment is disabled for this type.
    LUNA_RUNTIME_API bool is_type_move_assignable(typeinfo_t type);
    //! Checks whether one type is a trivially relocatable type.
    //! @details One type is trivially relocatable if:
    //! 1. It is a primitive or enumeration type, or
    //! 2. It is a structure or generic structure instanced type with `trivially_relocatable` set to `true`.
    //! @param[in] type The type object.
    //! @return Returns `true` if the specified type is a trivially relocatable type. 
    //! Returns `false` otherwise.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API bool is_type_trivially_relocatable(typeinfo_t type);

    //! Constructs one instance of the specified type.
    //! @details The construction is performed as follows:
    //! 1. If `type` is a trivially constructable type, fills the memory with zeros.
    //! 2. If `type` is a non-trivially-constructable type with user defined constructor function, calls the function.
    //! 3. If `type` is a non-trivially-constructable type without user defined constructor function, constructs every 
    //! property of the structure recursively.
    //! @param[in] type The type object.
    //! @param[in] data The pointer to the instance.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `data` must specify one valid memory address.
     LUNA_RUNTIME_API void construct_type(typeinfo_t type, void* data);
    //! Constructs one array of instances of the specified type.
    //! @details The construction is performed as follows:
    //! 1. If `type` is a trivially constructable type, fills the memory with zeros.
    //! 2. If `type` is a non-trivially-constructable type with user defined constructor function, calls the function.
    //! 3. If `type` is a non-trivially-constructable type without user defined constructor function, constructs every 
    //! property of the structure recursively.
    //! @param[in] type The type object.
    //! @param[in] data The pointer to the instance array.
    //! @param[in] count The number of instances to construct.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `data` must specify one valid memory address.
    LUNA_RUNTIME_API void construct_type_range(typeinfo_t type, void* data, usize count);
    //! Destructs one instance of the specified type.
    //! @details The destruction is performed as follows:
    //! 1. If `type` is a trivially destructable type, does nothing.
    //! 2. If `type` is a non-trivially-destructable type with user defined destructor function, calls the function.
    //! 3. If `type` is a non-trivially-destructable type without user defined destructor function, destructs every 
    //! property of the structure recursively.
    //! @param[in] type The type object.
    //! @param[in] data The pointer to the instance.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `data` must specify one valid memory address.
    LUNA_RUNTIME_API void destruct_type(typeinfo_t type, void* data);
    //! Destructs one array of instances of the specified type.
    //! @details The destruction is performed as follows:
    //! 1. If `type` is a trivially destructable type, does nothing.
    //! 2. If `type` is a non-trivially-destructable type with user defined destructor function, calls the function.
    //! 3. If `type` is a non-trivially-destructable type without user defined destructor function, destructs every 
    //! property of the structure recursively.
    //! @param[in] type The type object.
    //! @param[in] data The pointer to the instance array.
    //! @param[in] count The number of instances to destruct.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `data` must specify one valid memory address.
    LUNA_RUNTIME_API void destruct_type_range(typeinfo_t type, void* data, usize count);
    //! Copy constructs one instance of the specified type.
    //! @details The construction is performed as follows:
    //! 1. If `type` is a trivially copy constructable type, use @ref memcpy to copy instance data.
    //! 2. If `type` is a non-trivially-copy-constructable type with user defined copy constructor function, calls the function.
    //! 3. If `type` is a non-trivially-copy-constructable type without user defined copy constructor function, copy constructs every 
    //! property of the structure recursively.
    //! @param[in] type The type object.
    //! @param[in] dst The pointer to the instance to be copy constructed.
    //! @param[in] src The pointer to the instance to copy data from.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `dst` and `src` must specify one valid memory address.
    LUNA_RUNTIME_API void copy_construct_type(typeinfo_t type, void* dst, const void* src);
    //! Copy constructs one array of instances of the specified type.
    //! @details The construction is performed as follows:
    //! 1. If `type` is a trivially copy constructable type, use @ref memcpy to copy instance data.
    //! 2. If `type` is a non-trivially-copy-constructable type with user defined copy constructor function, calls the function.
    //! 3. If `type` is a non-trivially-copy-constructable type without user defined copy constructor function, copy constructs every 
    //! property of the structure recursively.
    //! @param[in] type The type object.
    //! @param[in] dst The pointer to the instance array to be copy constructed.
    //! @param[in] src The pointer to the instance array to copy data from.
    //! @param[in] count The number of instances to construct.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `dst` and `src` must specify one valid memory address.
    LUNA_RUNTIME_API void copy_construct_type_range(typeinfo_t type, void* dst, const void* src, usize count);
    //! Move constructs one instance of the specified type.
    //! @details The construction is performed as follows:
    //! 1. If `type` is a trivially move constructable type, use @ref memcpy to move instance data.
    //! 2. If `type` is a non-trivially-move-constructable type with user defined move constructor function, calls the function.
    //! 3. If `type` is a non-trivially-move-constructable type without user defined move constructor function, move constructs every 
    //! property of the structure recursively.
    //! @param[in] type The type object.
    //! @param[in] dst The pointer to the instance to be move constructed.
    //! @param[in] src The pointer to the instance to move data from.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `dst` and `src` must specify one valid memory address.
    LUNA_RUNTIME_API void move_construct_type(typeinfo_t type, void* dst, void* src);
    //! Move constructs one array of instances of the specified type.
    //! @details The construction is performed as follows:
    //! 1. If `type` is a trivially move constructable type, use @ref memcpy to move instance data.
    //! 2. If `type` is a non-trivially-move-constructable type with user defined move constructor function, calls the function.
    //! 3. If `type` is a non-trivially-move-constructable type without user defined move constructor function, move constructs every 
    //! property of the structure recursively.
    //! @param[in] type The type object.
    //! @param[in] dst The pointer to the instance array to be move constructed.
    //! @param[in] src The pointer to the instance array to move data from.
    //! @param[in] count The number of instances to construct.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `dst` and `src` must specify one valid memory address.
    LUNA_RUNTIME_API void move_construct_type_range(typeinfo_t type, void* dst, void* src, usize count);
    //! Copy assigns one instance of the specified type.
    //! @details The assignment is performed as follows:
    //! 1. If `type` is a trivially copy assignable type, use @ref memcpy to copy instance data.
    //! 2. If `type` is a non-trivially-copy-assignable type with user defined copy assignment function, calls the function.
    //! 3. If `type` is a non-trivially-copy-assignable type without user defined copy assignment function, copy assigns every 
    //! property of the structure recursively.
    //! @param[in] type The type object.
    //! @param[in] dst The pointer to the instance to be copy assigned.
    //! @param[in] src The pointer to the instance to copy data from.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `dst` and `src` must specify one valid memory address.
    LUNA_RUNTIME_API void copy_assign_type(typeinfo_t type, void* dst, const void* src);
    //! Copy assigns one array of instances of the specified type.
    //! @details The assignment is performed as follows:
    //! 1. If `type` is a trivially copy assignable type, use @ref memcpy to copy instance data.
    //! 2. If `type` is a non-trivially-copy-assignable type with user defined copy assignment function, calls the function.
    //! 3. If `type` is a non-trivially-copy-assignable type without user defined copy assignment function, copy assigns every 
    //! property of the structure recursively.
    //! @param[in] type The type object.
    //! @param[in] dst The pointer to the instance array to be copy assigned.
    //! @param[in] src The pointer to the instance array to copy data from.
    //! @param[in] count The number of instances to assign.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `dst` and `src` must specify one valid memory address.
    LUNA_RUNTIME_API void copy_assign_type_range(typeinfo_t type, void* dst, const void* src, usize count);
    //! Move assigns one instance of the specified type.
    //! @details The assignment is performed as follows:
    //! 1. If `type` is a trivially move assignable type, use @ref memcpy to move instance data.
    //! 2. If `type` is a non-trivially-move-assignable type with user defined move assignment function, calls the function.
    //! 3. If `type` is a non-trivially-move-assignable type without user defined move assignment function, move assigns every 
    //! property of the structure recursively.
    //! @param[in] type The type object.
    //! @param[in] dst The pointer to the instance to be move assigned.
    //! @param[in] src The pointer to the instance to move data from.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `dst` and `src` must specify one valid memory address.
    LUNA_RUNTIME_API void move_assign_type(typeinfo_t type, void* dst, void* src);
    //! Move assigns one array of instances of the specified type.
    //! @details The assignment is performed as follows:
    //! 1. If `type` is a trivially move assignable type, use @ref memcpy to move instance data.
    //! 2. If `type` is a non-trivially-move-assignable type with user defined move assignment function, calls the function.
    //! 3. If `type` is a non-trivially-move-assignable type without user defined move assignment function, move assigns every 
    //! property of the structure recursively.
    //! @param[in] type The type object.
    //! @param[in] dst The pointer to the instance array to be move assigned.
    //! @param[in] src The pointer to the instance array to move data from.
    //! @param[in] count The number of instances to assign.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `dst` and `src` must specify one valid memory address.
    LUNA_RUNTIME_API void move_assign_type_range(typeinfo_t type, void* dst, void* src, usize count);
    //! Relocates one instance of the specified type.
    //! @details The relocation is performed as follows:
    //! 1. If `type` is a trivially relocatable type, use @ref memcpy to move instance data.
    //! 2. If `type` is a non-trivially-relocatable type, use @ref move_construct_type to move construct one new instance on new location, 
    //! then use @ref destruct_type to destruct the old instance.
    //! @param[in] type The type object.
    //! @param[in] dst The pointer to the instance to be relocated.
    //! @param[in] src The pointer to the new location of the instance.
    LUNA_RUNTIME_API void relocate_type(typeinfo_t type, void* dst, void* src);
    //! Relocates one array of instances of the specified type.
    //! @details The relocation is performed as follows:
    //! 1. If `type` is a trivially relocatable type, use @ref memcpy to move instance data.
    //! 2. If `type` is a non-trivially-relocatable type, use @ref move_construct_type to move construct one new instance on new location, 
    //! then use @ref destruct_type to destruct the old instance.
    //! @param[in] type The type object.
    //! @param[in] dst The pointer to the instance array to be relocated.
    //! @param[in] src The pointer to the new location of the instance array.
    //! @param[in] count The number of instances to relocate.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `dst` and `src` must specify one valid memory address.
    LUNA_RUNTIME_API void relocate_type_range(typeinfo_t type, void* dst, void* src, usize count);

    //! The equality testing function used by the reflection system.
    //! @param[in] type The type object.
    //! @param[in] lhs The pointer to the first instance to be compared.
    //! @param[in] rhs The pointer to the second instance to be compared.
    //! @return Returns `true` if two instances are equal. Returns `false` otherwise.
    using equal_to_func_t = bool(typeinfo_t type, const void* lhs, const void* rhs);

    //! Checks whether the specified type supports equality testing.
    //! @param[in] type The type object.
    //! @return Returns `true` if the specified type supports equality testing. Returns `false` otherwise.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    LUNA_RUNTIME_API bool is_type_equatable(typeinfo_t type);
    //! Sets one type to support equality testing.
    //! @param[in] type The type object.
    //! @param[in] func The equality testing function to use.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `func` must specify one valid function.
    LUNA_RUNTIME_API void set_equatable(typeinfo_t type, equal_to_func_t* func);
    //! Checks whether two instances of one type are equal.
    //! @param[in] type The type object.
    //! @param[in] lhs The pointer to the first instance to be compared.
    //! @param[in] rhs The pointer to the second instance to be compared.
    //! @return Returns `true` if two instances are equal. Returns `false` otherwise.
    //! Returns `false` if the type does not support equality testing.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    LUNA_RUNTIME_API bool equal_to_type(typeinfo_t type, const void* lhs, const void* rhs);

    //! The hash code computing function used by the reflection system.
    //! @param[in] type The type of the instance.
    //! @param[in] inst The pointer to the instance.
    //! @return Returns the computed hash code.
    using hash_func_t = usize(typeinfo_t type, const void* inst);

    //! Checks whether the specified type supports hash code computing.
    //! @param[in] type The type object.
    //! @return Returns `true` if the specified type supports hash code computing. Returns `false` otherwise.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    LUNA_RUNTIME_API bool is_type_hashable(typeinfo_t type);
    //! Sets one type to support hash code computing.
    //! @param[in] type The type object.
    //! @param[in] func The hash code computing function to use.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `func` must specify one valid function.
    LUNA_RUNTIME_API void set_hashable(typeinfo_t type, hash_func_t* func);
    //! Computes the hash code of one instance of the specified type.
    //! @param[in] type The type of the instance.
    //! @param[in] inst The pointer to the instance.
    //! @return Returns the computed hash code. Returns `0` if the type does not support hash code computing.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    LUNA_RUNTIME_API usize hash_type(typeinfo_t type, const void* inst);

    //! Sets one attribute of the specified type.
    //! @param[in] type The type object.
    //! @param[in] name The name of the attribute to set.
    //! @param[in] value The value of the attribute.
    //! @remark If `type` specifies one generic type, the attribute will be applied to all instanced types of that generic type.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    //! * `name` must not be empty.
    LUNA_RUNTIME_API void set_type_attribute(typeinfo_t type, const Name& name, const Variant& value = Variant());
    //! Removes one attribute of the specified type.
    //! @param[in] type The type object.
    //! @param[in] name The name of the attribute to remove.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    //! * `name` must not be empty.
    LUNA_RUNTIME_API void remove_type_attribute(typeinfo_t type, const Name& name);
    //! Checks whether the attribute of the specified type exists.
    //! @param[in] type The type object.
    //! @param[in] name The name of the attribute to check.
    //! @return Returns `true` if the attribute exists. Returns `false` otherwise.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    //! * `name` must not be empty.
    LUNA_RUNTIME_API bool check_type_attribute(typeinfo_t type, const Name& name);
    //! Gets the attribute of the specified type.
    //! @param[in] type The type object.
    //! @param[in] name The name of the attribute to get.
    //! @return Returns the requested attribute. Returns one null variant if the attribute does not exist.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    //! * `name` must not be empty.
    LUNA_RUNTIME_API Variant get_type_attribute(typeinfo_t type, const Name& name);
    //! Gets all attributes of the specified type.
    //! @param[in] type The type object.
    //! @return Returns one vector that contains attribute names of all attributes of the specified type.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API Vector<Name> get_type_attributes(typeinfo_t type);

    //! Sets one attribute of the specified property.
    //! @param[in] type The type object.
    //! @param[in] property The property name.
    //! @param[in] name The name of the attribute to set.
    //! @param[in] value The value of the attribute.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `property` must not be empty.
    //! * `name` must not be empty.
    LUNA_RUNTIME_API void set_property_attribute(typeinfo_t type, const Name& property, const Name& name, const Variant& value = Variant());
    //! Removes one attribute of the specified property.
    //! @param[in] type The type object.
    //! @param[in] property The property name.
    //! @param[in] name The name of the attribute to remove.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `property` must not be empty.
    //! * `name` must not be empty.
    LUNA_RUNTIME_API void remove_property_attribute(typeinfo_t type, const Name& property, const Name& name);
    //! Checks whether the attribute of the specified property exists.
    //! @param[in] type The type object.
    //! @param[in] property The property name.
    //! @param[in] name The name of the attribute to check.
    //! @return Returns `true` if the attribute exists. Returns `false` otherwise.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `property` must not be empty.
    //! * `name` must not be empty.
    LUNA_RUNTIME_API bool check_property_attribute(typeinfo_t type, const Name& property, const Name& name);
    //! Gets the attribute of the specified property.
    //! @param[in] type The type object.
    //! @param[in] property The property name.
    //! @param[in] name The name of the attribute to get.
    //! @return Returns the requested attribute. Returns one null variant if the attribute does not exist.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `property` must not be empty.
    //! * `name` must not be empty.
    LUNA_RUNTIME_API Variant get_property_attribute(typeinfo_t type, const Name& property, const Name& name);
    //! Gets all attributes of the specified property.
    //! @param[in] type The type object.
    //! @param[in] property The property name.
    //! @return Returns one vector that contains attribute names of all attributes of the specified property.
    //! @par Valid Usage
    //! * `type` must specify one valid type object and cannot be a generic structure type.
    //! * `property` must not be empty.
    LUNA_RUNTIME_API Vector<Name> get_property_attributes(typeinfo_t type, const Name& property);

    // Structure and enumeration type registration.

    //! Describes one structure property.
    struct StructurePropertyDesc
    {
        //! The property name.
        Name name;
        //! The property type.
        typeinfo_t type;
        //! The offset, in bytes, from the beginning of the structure to the beginning of the property.
        usize offset;
        StructurePropertyDesc() = default;
        StructurePropertyDesc(const Name& name, typeinfo_t type, usize offset) :
            name(name),
            type(type),
            offset(offset) {}
        StructurePropertyDesc(const StructurePropertyDesc&) = default;
        StructurePropertyDesc(StructurePropertyDesc&&) = default;
        StructurePropertyDesc& operator=(const StructurePropertyDesc&) = default;
        StructurePropertyDesc& operator=(StructurePropertyDesc&&) = default;
    };

    //! Describes one enumeration option.
    struct EnumerationOptionDesc
    {
        //! The option name.
        Name name;
        //! The underlying value of the option.
        i64 value;
        EnumerationOptionDesc() = default;
        EnumerationOptionDesc(const Name& name, i64 value) :
            name(name),
            value(value) {}
        EnumerationOptionDesc(const EnumerationOptionDesc&) = default;
        EnumerationOptionDesc(EnumerationOptionDesc&&) = default;
        EnumerationOptionDesc& operator=(const EnumerationOptionDesc&) = default;
        EnumerationOptionDesc& operator=(EnumerationOptionDesc&&) = default;
    };

    //! The structure constructor used by the reflection system.
    //! @param[in] type The type of the instance.
    //! @param[in] inst The instance data.
    using structure_ctor_t = void(typeinfo_t type, void* inst);
    //! The structure destructor used by the reflection system.
    //! @param[in] type The type of the instance.
    //! @param[in] inst The instance data.
    using structure_dtor_t = void(typeinfo_t type, void* inst);
    //! The structure copy constructor used by the reflection system.
    //! @param[in] type The type of the instance.
    //! @param[in] dst The instance data to construct.
    //! @param[in] src The instance data to copy data from.
    using structure_copy_ctor_t = void(typeinfo_t type, void* dst, const void* src);
    //! The structure move constructor used by the reflection system.
    //! @param[in] type The type of the instance.
    //! @param[in] dst The instance data to construct.
    //! @param[in] src The instance data to move data from.
    using structure_move_ctor_t = void(typeinfo_t type, void* dst, void* src);
    //! The structure copy assignment operator used by the reflection system.
    //! @param[in] type The type of the instance.
    //! @param[in] dst The instance data to assign.
    //! @param[in] src The instance data to copy data from.
    using structure_copy_assign_t = void(typeinfo_t type, void* dst, const void* src);
    //! The structure move assignment operator used by the reflection system.
    //! @param[in] type The type of the instance.
    //! @param[in] dst The instance data to assign.
    //! @param[in] src The instance data to move data from.
    using structure_move_assign_t = void(typeinfo_t type, void* dst, void* src);

    //! Describes one structure type.
    struct StructureTypeDesc
    {
        //! The GUID of the structure type. This should be unique for every type.
        Guid guid;
        //! The name of the structure type.
        Name name;
        //! The alias of the structure type. This can be empty.
        //! The alias is used to identify types with the same name. This can be used for generic specialization types.
        Name alias;
        //! The size of the structure type, this should include the size for the base type of this type.
        usize size;
        //! The alignment of the structure type.
        usize alignment;
        //! The base type of this structure type.
        typeinfo_t base_type = nullptr;
        //! The constructor function for this type. If `nullptr`, the default constructor will
        //! be used. See remarks of @ref construct_type for default constructor behavior.
        structure_ctor_t* ctor = nullptr;
        //! The destructor function for this type. If `nullptr`, the default destructor will be used.
        //! See remarks of @ref destruct_type for default constructor behavior.
        structure_dtor_t* dtor = nullptr;
        //! The copy constructor for this type. If `nullptr`, the default copy constructor will
        //! be used.
        //! See remarks of @ref copy_construct_type for default constructor behavior.
        structure_copy_ctor_t* copy_ctor = nullptr;
        //! The move constructor for this type. If `nullptr`, the default move constructor will be used.
        //! See remarks of @ref move_construct_type for default constructor behavior.
        structure_move_ctor_t* move_ctor = nullptr;
        //! The copy assignment operator for this type. If `nullptr`, the default copy assignment operator will be used.
        //! See remarks of @ref copy_assign_type for default constructor behavior.
        structure_copy_assign_t* copy_assign = nullptr;
        //! The mvoe assignment operator for this type. If `nullptr`, the default move assignment operator will be used.
        //! See remarks of @ref move_assign_type for default constructor behavior.
        structure_move_assign_t* move_assign = nullptr;
        //! The properties of this structure type.
        Span<const StructurePropertyDesc> properties;
        //! Whether this structure is trivially relocatable. One structure is trivially relocatable if its content can be
        //! moved to another memory address using @ref memcpy, and using the instance on new memory location behaves the same
        //! as the instance on old memory location.
        bool trivially_relocatable = true;
        //! Whether this structure is abstract. One abstract structure cannot be used to construct instances, but can be used
        //! as base class for derived structures.
        bool abstract = false;
    };

    //! Describes the information of one generic structure instantiation operation.
    //! @details This is returned by the instantiation callback function when one new generic structure instanced type is
    //! required.
    struct GenericStructureInstantiateInfo
    {
        //! The size of the structure type, this should include the size for the base type of this type.
        usize size;
        //! The alignment of the structure type.
        usize alignment;
        //! The base type of this structure type.
        typeinfo_t base_type = nullptr;
        //! The constructor function for this type. If `nullptr`, the default constructor will
        //! be used.
        structure_ctor_t* ctor = nullptr;
        //! The destructor function for this type. If `nullptr`, the default destructor will be used.
        structure_dtor_t* dtor = nullptr;
        //! The copy constructor for this type. If `nullptr`, the type is considered trivially copy constructable.
        //! Use @ref get_unsupported_copy_ctor for types that explicitly disable copy construction.
        structure_copy_ctor_t* copy_ctor = nullptr;
        //! The move constructor for this type. If `nullptr`, the type is considered trivially move constructable.
        //! Use @ref get_unsupported_move_ctor for types that explicitly disable move construction.
        structure_move_ctor_t* move_ctor = nullptr;
        //! The copy assignment operator for this type. If `nullptr`, the type is considered trivially copy assignable.
        //! Use @ref get_unsupported_copy_assign for types that explicitly disable copy assignment.
        structure_copy_assign_t* copy_assign = nullptr;
        //! The move assignment operator for this type. If `nullptr`, the type is considered trivially move assignable.
        //! Use @ref get_unsupported_move_assign for types that explicitly disable move assignment.
        structure_move_assign_t* move_assign = nullptr;
        //! The properties of this structure type.
        Array<StructurePropertyDesc> properties;
        //! Whether this structure is trivially relocatable.
        bool trivially_relocatable = true;
    };

    //! The generic structure instantiation function called by the reflection system when one new generic structure instanced type is
    //! required.
    //! @param[in] generic_type The generic type to instantiate.
    //! @param[in] generic_arguments Types that are used as arguments to instantiate one generic structure instanced type.
    using generic_structure_instantiate_t = GenericStructureInstantiateInfo(typeinfo_t generic_type, Span<const GenericArgument> generic_arguments);

    //! Describes one generic structure type.
    struct GenericStructureTypeDesc
    {
        //! The GUID of the structure type. This should be unique for every type.
        Guid guid;
        //! The name of the structure type.
        Name name;
        //! The alias of the structure type. This can be empty.
        //! The alias is used to identify types with the same name. This can be used for generic specialization types.
        Name alias;
        //! The names for every generic parameter.
        //! This is only used as hints for users.
        Span<const Name> generic_parameter_names;
        //! Whether this type suports variable number of generic arguments.
        //! If this is `true`, the user may specify zero, one or more generic arguments after arguments specified in `generic_argument_names`.
        //! This is only used as hints for users.
        bool variable_generic_parameters;
        //! The function used to create generic instants for this generic type.
        generic_structure_instantiate_t* instantiate;
    };

    //! Describes one enumeration type.
    struct EnumerationTypeDesc
    {
        //! The GUID of the enumeration type. This should be unique for every type.
        Guid guid;
        //! The name of the enumeration type.
        Name name;
        //! The alias of the enumeration type. This can be empty.
        //! The alias is used to identify types with the same name. This can be used for generic specialization types.
        Name alias;
        //! The underlying type of the enumeration, which is the type that the enumeration value is stored as.
        //! This type must be a primitive integer type.
        typeinfo_t underlying_type;
        //! A list of options for this enumeration.
        Span<const EnumerationOptionDesc> options;
        //! Whether this enumeration is a multi-value enumeration.
        //! A multi-value enumeration uses one unique bit of the value for every possible option, while a single-value 
        //! enumeration uses one unique value for every possible option. 
        //! For example, for one enumeration with `u16` underlying type, 16 possible options may present if the 
        //! enumeration is a multi-value enumeration, and 65536 possible options may present if the enumeration is 
        //! a noral enumeration.
        bool multienum;
    };

    //! Registers one structure type.
    //! @details If one type with the same name or GUID already exists, the new type will not be registered.
    //! @param[in] desc The structure type descriptor.
    //! @return Returns the type object of the new structure type if the type is successfully registered.
    //! Returns the type object of the existing type if one type with the same name or GUID already exists.
    LUNA_RUNTIME_API typeinfo_t register_struct_type(const StructureTypeDesc& desc);
    //! Registers one generic structure type.
    //! @details If one type with the same name or GUID already exists, the new type will not be registered.
    //! @param[in] desc The generic structure type descriptor.
    //! @return Returns the type object of the new generic structure type if the type is successfully registered.
    //! Returns the type object of the existing type if one type with the same name or GUID already exists.
    LUNA_RUNTIME_API typeinfo_t register_generic_struct_type(const GenericStructureTypeDesc& desc);
    //! Registers one enumeration type.
    //! @details If one type with the same name or GUID already exists, the new type will not be registered.
    //! @param[in] desc The enumeration type descriptor.
    //! @return Returns the type object of the new enumeration type if the type is successfully registered.
    //! Returns the type object of the existing type if one type with the same name or GUID already exists.
    LUNA_RUNTIME_API typeinfo_t register_enum_type(const EnumerationTypeDesc& desc);

    //! Gets properties of the specified structure.
    //! @param[in] type The type to query.
    //! @param[out] out_properties Returns properties of the specified structure. Existing elements in the vector will not be modified.
    //! If `type` is not a structure or generic structure instanced type, this vector is not changed.
    //! @param[in] include_base_type Whether to query properties that belongs to the base type of this structure type if this structure type has
    //! base type. If this is `false`, only properties that belongs to this type (not the base type) will be returned.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API void get_struct_properties(typeinfo_t type, Vector<StructurePropertyDesc>& out_properties, bool include_base_type = true);

    //! Gets the base type of the specified type.
    //! @param[in] type The type to query.
    //! @return Returns the base type of the specified type.
    //! Returns `nullptr` if the specified type is not a structure type, or if the type
    //! does not have a base type.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API typeinfo_t get_base_type(typeinfo_t type);

    //! Gets options of the specified enumeration.
    //! @param[in] type The type to query.
    //! @return Returns options of the specified enumeration. The returned buffer is valid until SDK shutdown.
    //! Returns one empty range if `type` is not an enumeration type.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API Span<const EnumerationOptionDesc> get_enum_options(typeinfo_t type);

    //! Gets the underlying type of the specified enumeration.
    //! @param[in] type The type to query.
    //! @return Returns the underlying type of the specified enumeration.
    //! Returns `nullptr` if `type` is not an enumeration type.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API typeinfo_t get_enum_underlying_type(typeinfo_t type);
    
    //! Checks if the specified type is a multi-value enumeration type.
    //! @param[in] type The type to query.
    //! @return Returns `true` if the specified type is a multi-value enumeration type.
    //! Returns `false` otherwise.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API bool is_multienum_type(typeinfo_t type);

    //! Extracts the mapped value of the enumeration, regardless of the underlying type of the enumeration.
    //! @param[in] type The type of the instance.
    //! @param[in] data The instance data.
    //! @return Returns the mapped value of the enumeration converted to signed 64-bit integer.
    //! @par Valid Usage
    //! * `type` must specify one valid enumeration type object.
    //! * `data` must specify one valid instance whose type is `type`.
    LUNA_RUNTIME_API i64 get_enum_instance_value(typeinfo_t type, const void* data);

    //! Sets the enumeration value to the specified mapped value.
    //! @details The value is converted to the underlying type of the enumeration before set.
    //! @param[in] type The type of the instance.
    //! @param[in] data The instance data.
    //! @param[in] value The value to set.
    //! @par Valid Usage
    //! * `type` must specify one valid enumeration type object.
    //! * `data` must specify one valid instance whose type is `type`.
    LUNA_RUNTIME_API void set_enum_instance_value(typeinfo_t type, void* data, i64 value);

    //! Gets the generic structure type from one generic structure instanced type.
    //! @param[in] type The type of the generic structure instanced type to query.
    //! @return Returns the generic structure type that instantiated the generic structure instanced type.
    //! Returns `nullptr` if `type` is not a generic structure instanced type.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API typeinfo_t get_struct_generic_type(typeinfo_t type);
    
    //! Gets the generic arguments used to instantiate one generic structure instanced type.
    //! @param[in] type The type to query.
    //! @return Returns the generic arguments of the type.
    //! Returns one empty span if `type` is not a generic structure instanced type.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API Span<const GenericArgument> get_struct_generic_arguments(typeinfo_t type);

    //! Gets the generic parameter names of the specified type.
    //! @param[in] type The type to query.
    //! @return Returns the generic arguments of the type.
    //! Returns one empty span if `type` is not a generic structure type or a generic structure instanced type.
    //! @par Valid Usage
    //! * `type` must specify one valid type object.
    LUNA_RUNTIME_API Span<const Name> get_struct_generic_parameter_names(typeinfo_t type);

    //! The default equality comparison function used by the reflection system.
    template <typename _Ty>
    inline bool default_equal_to(typeinfo_t type, const void* lhs, const void* rhs)
    {
        return equal_to<_Ty>()(*((const _Ty*)lhs), *((const _Ty*)rhs));
    }

    //! The default hashing function used by the reflection system.
    template <typename _Ty>
    inline usize default_hash(typeinfo_t type, const void* inst)
    {
        return hash<_Ty>()(*((const _Ty*)inst));
    }

    //! The default constructor used by the reflection system.
    template <typename _Ty>
    inline void default_ctor(typeinfo_t type, void* inst)
    {
        value_construct((_Ty*)inst);
    }

    //! The default destructor used by the reflection system.
    template <typename _Ty>
    inline void default_dtor(typeinfo_t type, void* inst)
    {
        ((_Ty*)inst)->~_Ty();
    }

    //! The default copy constructor used by the reflection system.
    template <typename _Ty>
    inline void default_copy_ctor(typeinfo_t type, void* dst, const void* src)
    {
        copy_construct((_Ty*)dst, (const _Ty*)src);
    }

    //! The default move constructor used by the reflection system.
    template <typename _Ty>
    inline void default_move_ctor(typeinfo_t type, void* dst, void* src)
    {
        move_construct((_Ty*)dst, (_Ty*)src);
    }

    //! The default copy assignment function used by the reflection system.
    template <typename _Ty>
    inline void default_copy_assign(typeinfo_t type, void* dst, const void* src)
    {
        copy_assign((_Ty*)dst, (const _Ty*)src);
    }

    //! The default move assignment function used by the reflection system.
    template <typename _Ty>
    inline void default_move_assign(typeinfo_t type, void* dst, void* src)
    {
        move_assign((_Ty*)dst, (_Ty*)src);
    }

    //! Sentinel function invoked when copy construction is attempted on a type that does not support it.
    LUNA_RUNTIME_API void unsupported_copy_ctor(typeinfo_t type, void* dst, const void* src);
    //! Sentinel function invoked when move construction is attempted on a type that does not support it.
    LUNA_RUNTIME_API void unsupported_move_ctor(typeinfo_t type, void* dst, void* src);
    //! Sentinel function invoked when copy assignment is attempted on a type that does not support it.
    LUNA_RUNTIME_API void unsupported_copy_assign(typeinfo_t type, void* dst, const void* src);
    //! Sentinel function invoked when move assignment is attempted on a type that does not support it.
    LUNA_RUNTIME_API void unsupported_move_assign(typeinfo_t type, void* dst, void* src);

    //! Gets the canonical sentinel function pointer for unsupported copy construction.
    LUNA_RUNTIME_API structure_copy_ctor_t* get_unsupported_copy_ctor();
    //! Gets the canonical sentinel function pointer for unsupported move construction.
    LUNA_RUNTIME_API structure_move_ctor_t* get_unsupported_move_ctor();
    //! Gets the canonical sentinel function pointer for unsupported copy assignment.
    LUNA_RUNTIME_API structure_copy_assign_t* get_unsupported_copy_assign();
    //! Gets the canonical sentinel function pointer for unsupported move assignment.
    LUNA_RUNTIME_API structure_move_assign_t* get_unsupported_move_assign();

    template <typename _Ty>
    constexpr bool can_default_copy_construct_v = requires(_Ty* dst, const _Ty* src) { new (dst) _Ty(*src); };

    template <typename _Ty>
    constexpr bool can_default_move_construct_v = requires(_Ty* dst, _Ty* src) { new (dst) _Ty(static_cast<_Ty&&>(*src)); };

    template <typename _Ty>
    constexpr bool can_default_copy_assign_v = requires(_Ty* dst, const _Ty* src) { (*dst) = (*src); };

    template <typename _Ty>
    constexpr bool can_default_move_assign_v = requires(_Ty* dst, _Ty* src) { (*dst) = static_cast<_Ty&&>(*src); };

    //! Registers one structure type to the type system. The structure type must have metadata declared by
    //! LunaMetaTool or one @ref lustruct macro defined in the structure body.
    //! @param[in] properties A list of properties that should be tracked by the type system. The user can use
    //! @ref luproperty macro to declare properties conveniently.
    //! @param[in] base_type The base type of the type to register. This can be `nullptr`.
    //! @return Returns the registered structure type.
    template <typename _Ty>
    typeinfo_t register_struct_type(Span<const StructurePropertyDesc> properties, typeinfo_t base_type = nullptr)
    {
        StructureTypeDesc desc;
        desc.guid = Meta::StructMetaData<_Ty>::__guid;
        desc.name = Meta::StructMetaData<_Ty>::__name;
        desc.alias = Name();
        desc.base_type = base_type;
        desc.size = sizeof(_Ty);
        desc.alignment = alignof(_Ty);
        desc.ctor = is_trivially_constructible_v<_Ty> ? nullptr : default_ctor<_Ty>;
        desc.dtor = is_trivially_destructible_v<_Ty> ? nullptr : default_dtor<_Ty>;
        if constexpr (can_default_copy_construct_v<_Ty> && !is_trivially_copy_constructible_v<_Ty>)
        {
            desc.copy_ctor = default_copy_ctor<_Ty>;
        }
        else if constexpr (!can_default_copy_construct_v<_Ty>)
        {
            desc.copy_ctor = get_unsupported_copy_ctor();
        }
        if constexpr (can_default_move_construct_v<_Ty> && !is_trivially_move_constructible_v<_Ty>)
        {
            desc.move_ctor = default_move_ctor<_Ty>;
        }
        else if constexpr (!can_default_move_construct_v<_Ty>)
        {
            desc.move_ctor = get_unsupported_move_ctor();
        }
        if constexpr (can_default_copy_assign_v<_Ty> && !is_trivially_copy_assignable_v<_Ty>)
        {
            desc.copy_assign = default_copy_assign<_Ty>;
        }
        else if constexpr (!can_default_copy_assign_v<_Ty>)
        {
            desc.copy_assign = get_unsupported_copy_assign();
        }
        if constexpr (can_default_move_assign_v<_Ty> && !is_trivially_move_assignable_v<_Ty>)
        {
            desc.move_assign = default_move_assign<_Ty>;
        }
        else if constexpr (!can_default_move_assign_v<_Ty>)
        {
            desc.move_assign = get_unsupported_move_assign();
        }
        desc.properties = properties;
        desc.trivially_relocatable = is_trivially_relocatable_v<_Ty>;
        desc.abstract = false;
        return register_struct_type(desc);
    }

    template <typename _Ty>
    Vector<StructurePropertyDesc> generated_struct_properties()
    {
        Vector<StructurePropertyDesc> properties;
        if constexpr (requires { Meta::StructMetaData<_Ty>::__properties; })
        {
            for (const auto& property : Meta::StructMetaData<_Ty>::__properties)
            {
                properties.push_back(StructurePropertyDesc(property.name, property.type(), property.offset));
            }
        }
        return properties;
    }

    template <typename _Ty>
    typeinfo_t register_struct_type()
    {
        auto properties = generated_struct_properties<_Ty>();
        return register_struct_type<_Ty>(Span<const StructurePropertyDesc>(properties.data(), properties.size()));
    }

    template <typename _Ty>
    typeinfo_t register_struct_type(typeinfo_t base_type)
    {
        auto properties = generated_struct_properties<_Ty>();
        return register_struct_type<_Ty>(Span<const StructurePropertyDesc>(properties.data(), properties.size()), base_type);
    }

    template <typename _Ty>
    typeinfo_t register_abstract_struct_type(Span<const StructurePropertyDesc> properties, typeinfo_t base_type = nullptr)
    {
        StructureTypeDesc desc;
        desc.guid = Meta::StructMetaData<_Ty>::__guid;
        desc.name = Meta::StructMetaData<_Ty>::__name;
        desc.alias = Name();
        desc.base_type = base_type;
        desc.size = sizeof(_Ty);
        desc.alignment = alignof(_Ty);
        desc.ctor = nullptr;
        desc.dtor = is_trivially_destructible_v<_Ty> ? nullptr : default_dtor<_Ty>;
        desc.copy_ctor = get_unsupported_copy_ctor();
        desc.move_ctor = get_unsupported_move_ctor();
        if constexpr (can_default_copy_assign_v<_Ty> && !is_trivially_copy_assignable_v<_Ty>)
        {
            desc.copy_assign = default_copy_assign<_Ty>;
        }
        else if constexpr (!can_default_copy_assign_v<_Ty>)
        {
            desc.copy_assign = get_unsupported_copy_assign();
        }
        if constexpr (can_default_move_assign_v<_Ty> && !is_trivially_move_assignable_v<_Ty>)
        {
            desc.move_assign = default_move_assign<_Ty>;
        }
        else if constexpr (!can_default_move_assign_v<_Ty>)
        {
            desc.move_assign = get_unsupported_move_assign();
        }
        desc.properties = properties;
        desc.trivially_relocatable = is_trivially_relocatable_v<_Ty>;
        desc.abstract = true;
        return register_struct_type(desc);
    }

    template <typename _Ty>
    typeinfo_t register_abstract_struct_type()
    {
        auto properties = generated_struct_properties<_Ty>();
        return register_abstract_struct_type<_Ty>(Span<const StructurePropertyDesc>(properties.data(), properties.size()));
    }

    template <typename _Ty>
    typeinfo_t register_abstract_struct_type(typeinfo_t base_type)
    {
        auto properties = generated_struct_properties<_Ty>();
        return register_abstract_struct_type<_Ty>(Span<const StructurePropertyDesc>(properties.data(), properties.size()), base_type);
    }

    //! Registers one enumeration type to the type system. The enumeration type must have one @ref luenum
    //! macro defined directly in `Luna` namespace.
    //! @param[in] options A list of options that should be tracked by the type system. The user can use
    //! @ref luoption macro to declare options conveniently.
    //! @param[in] multienum Whether this enumeration type is a multi-value enumeration. See remarks of @ref 
    //! EnumerationTypeDesc for details.
    //! @return Returns the registered structure type.
    template <typename _Ty>
    typeinfo_t register_enum_type(Span<const EnumerationOptionDesc> options, bool multienum = false)
    {
        EnumerationTypeDesc desc;
        desc.guid = Meta::EnumMetadata<_Ty>::__guid;
        desc.name = Meta::EnumMetadata<_Ty>::__name;
        desc.alias = Name();
        desc.underlying_type = typeof<underlying_type_t<_Ty>>();
        desc.options = options;
        desc.multienum = multienum;
        return register_enum_type(desc);
    }

    template <typename _Ty>
    typeinfo_t register_enum_type(bool multienum = false)
    {
        Vector<EnumerationOptionDesc> options;
        if constexpr (requires { Meta::EnumMetadata<_Ty>::__options; })
        {
            for (const auto& option : Meta::EnumMetadata<_Ty>::__options)
            {
                options.push_back(EnumerationOptionDesc(option.name, option.value));
            }
        }
        return register_enum_type<_Ty>(Span<const EnumerationOptionDesc>(options.data(), options.size()), multienum);
    }

    namespace Meta
    {
        template <typename _Ty>
        typeinfo_t register_reflected_struct_type(typeinfo_t base_type = nullptr)
        {
            if (auto type = typeof<_Ty>())
            {
                return type;
            }
            return base_type ? register_struct_type<_Ty>(base_type) : register_struct_type<_Ty>();
        }

        template <typename _Ty>
        typeinfo_t register_reflected_enum_type(bool multienum = false)
        {
            if (auto type = typeof<_Ty>())
            {
                return type;
            }
            return register_enum_type<_Ty>(multienum);
        }
    }

    //! @}
}
