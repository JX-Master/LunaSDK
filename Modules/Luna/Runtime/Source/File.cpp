/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
* 
* @file File.cpp
* @author JXMaster
* @date 2019/9/29
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_RUNTIME_API LUNA_EXPORT
#include "FileImpl.hpp"
#include "../Path.hpp"

namespace Luna
{
    LUNA_RUNTIME_API R<Ref<IFile>> open_file(const c8* filename, FileOpenFlag flags, FileCreationMode creation)
    {
        auto file = new_object<File>();
        auto r = Platform::open_file(filename, flags, creation, file->m_file);
        if(r != Platform::Result::success)
        {
            ResultCode err = encode_platform_result(r).errcode();
#ifdef LUNA_DEBUG
            return set_error(err, "Failed to open file %s: %s", filename, explain(err));
#else
            return err;
#endif
        }
        return Ref<IFile>(file);
    }
    LUNA_RUNTIME_API R<Blob> load_file_data(IFile* file)
    {
        Blob ret;
        lutry
        {
            lulet(cursor, file->tell());
            luexp(file->seek(0, SeekMode::begin));
            ret.resize((usize)file->get_size());
            luexp(file->read(ret.data(), ret.size()));
            luexp(file->seek((i64)cursor, SeekMode::begin));
        }
        lucatchret;
        return ret;
    }
    LUNA_RUNTIME_API R<FileAttribute> get_file_attribute(const c8* filename)
    {
        FileAttribute attr;
        auto r = Platform::get_file_attribute(filename, attr);
        if(r != Platform::Result::success) return encode_platform_result(r).errcode();
        return attr;
    }
    LUNA_RUNTIME_API RV copy_file(const c8* from_path, const c8* to_path)
    {
        return encode_platform_result(Platform::copy_file(from_path, to_path));
    }
    LUNA_RUNTIME_API RV move_file(const c8* from_path, const c8* to_path, FileMoveFlag flags)
    {
        if(!from_path || !to_path || !from_path[0] || !to_path[0]) return E_BAD_ARGUMENTS;
        if((flags & ~(FileMoveFlag::allow_overwrite | FileMoveFlag::no_copy)) != FileMoveFlag::none) return E_BAD_ARGUMENTS;
        if(test_flags(flags, FileMoveFlag::allow_overwrite))
        {
            if(!strcmp(from_path, to_path)) return E_BAD_ARGUMENTS;
            lutry
            {
                lulet(source, get_file_attribute(from_path));
                auto destination = get_file_attribute(to_path);
                if(succeeded(destination))
                {
                    if(test_flags(source.attributes, FileAttributeFlag::directory) ||
                        test_flags(destination.get().attributes, FileAttributeFlag::directory)) return E_IS_DIRECTORY;
                }
                else if(unwrap_errcode(destination.errcode()) != E_NOT_FOUND) return destination.errcode();
            }
            lucatchret;
        }
        return encode_platform_result(Platform::move_file(from_path, to_path, flags));
    }
    LUNA_RUNTIME_API RV delete_file(const c8* filename)
    {
        return encode_platform_result(Platform::delete_file(filename));
    }
    LUNA_RUNTIME_API R<Ref<IFileIterator>> open_dir(const c8* dir_path)
    {
        auto iter = new_object<FileIterator>();
        auto r = Platform::open_dir(dir_path, iter->m_iter);
        if(r != Platform::Result::success) return encode_platform_result(r).errcode();
        return Ref<IFileIterator>(iter);
    }
    LUNA_RUNTIME_API RV create_dir(const c8* pathname)
    {
        return encode_platform_result(Platform::create_dir(pathname));
    }
    LUNA_RUNTIME_API const c8* get_current_dir()
    {
        return Platform::get_current_dir();
    }
    LUNA_RUNTIME_API void release_current_dir(const c8* path)
    {
        Platform::release_current_dir(path);
    }
    LUNA_RUNTIME_API RV set_current_dir(const c8* path)
    {
        return encode_platform_result(Platform::set_current_dir(path));
    }
    LUNA_RUNTIME_API const c8* get_process_path()
    {
        return Platform::get_process_path();
    }
    LUNA_RUNTIME_API void release_process_path(const c8* path)
    {
        Platform::release_process_path(path);
    }
    LUNA_RUNTIME_API const c8* get_temp_dir()
    {
        return Platform::get_temp_dir();
    }
    LUNA_RUNTIME_API void release_temp_dir(const c8* path)
    {
        Platform::release_temp_dir(path);
    }
    LUNA_RUNTIME_API RV create_dir_recursive(const c8* path)
    {
        if(!path || !path[0]) return E_BAD_ARGUMENTS;
        auto existing = get_file_attribute(path);
        if(succeeded(existing))
        {
            return test_flags(existing.get().attributes, FileAttributeFlag::directory) ? ok : E_NOT_DIRECTORY;
        }
        Path parsed(path);
        if(!parsed.valid() || parsed.size() == 0) return E_BAD_ARGUMENTS;
        Path current;
        current.flags() = parsed.flags();
        current.root() = parsed.root();
        lutry
        {
            for(const Name& node : parsed)
            {
                current.push_back(node);
                String encoded = current.encode(PathSeparator::system_preferred);
                RV r = create_dir(encoded.c_str());
                if(failed(r))
                {
                    if(unwrap_errcode(r.errcode()) == E_ALREADY_EXISTS)
                    {
                        lulet(attr, get_file_attribute(encoded.c_str()));
                        if(!test_flags(attr.attributes, FileAttributeFlag::directory))
                        {
                            return E_NOT_DIRECTORY;
                        }
                    }
                    else
                    {
                        return r;
                    }
                }
            }
        }
        lucatchret;
        return ok;
    }
    LUNA_RUNTIME_API RV delete_file_recursive(const c8* path)
    {
        if(!path || !path[0]) return E_BAD_ARGUMENTS;
        bool is_link = false;
        auto link_res = Platform::is_symbolic_link(path, is_link);
        if(link_res != Platform::Result::success) return encode_platform_result(link_res);
        if(is_link)
        {
            return delete_file(path);
        }
        lutry
        {
            lulet(attr, get_file_attribute(path));
            if(!test_flags(attr.attributes, FileAttributeFlag::directory))
            {
                return delete_file(path);
            }
            Vector<String> children;
            {
                lulet(iter, open_dir(path));
                while(iter->is_valid())
                {
                    const c8* name = iter->get_filename();
                    if(name && strcmp(name, ".") != 0 && strcmp(name, "..") != 0)
                    {
                        children.emplace_back(name);
                    }
                    iter->move_next();
                }
            }
            Path base(path);
            for(const String& child : children)
            {
                Path child_path = base;
                child_path.push_back(child);
                String encoded = child_path.encode(PathSeparator::system_preferred);
                luexp(delete_file_recursive(encoded.c_str()));
            }
            luexp(delete_file(path));
        }
        lucatchret;
        return ok;
    }
}
