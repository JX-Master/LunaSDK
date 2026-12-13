/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
* 
* @file MainEditor.cpp
* @author JXMaster
* @date 2020/4/27
*/
#include "MainEditor.hpp"

#include <Luna/EditorGUI/EditorGUI.hpp>

#include "Assets/Texture.hpp"
#include "Assets/MeshAsset.hpp"
#include "Assets/Scene.hpp"
#include "Assets/Model.hpp"
#include "Assets/Material.hpp"

#include <Luna/VFS/VFS.hpp>
#include <Luna/VFS/NativeFileSystem.hpp>
#include <Luna/Window/MessageBox.hpp>
#if defined(LUNA_PLATFORM_MACOS)
#include <Luna/Window/ApplicationMenu.hpp>
#endif

#include "Camera.hpp"
#include "Transform.hpp"
#include "Light.hpp"
#include "SceneSettings.hpp"
#include "ModelRenderer.hpp"
#include <Luna/Runtime/Serialization.hpp>
#include "World.hpp"
#include "Scene.hpp"

#include "RenderPasses/SkyBoxPass.hpp"
#include "RenderPasses/ToneMappingPass.hpp"
#include "RenderPasses/WireframePass.hpp"
#include "RenderPasses/GeometryPass.hpp"
#include "RenderPasses/DeferredLightingPass.hpp"
#include "RenderPasses/BufferVisualizationPass.hpp"
#include "RenderPasses/BloomPass.hpp"
#include "Studio.meta.generated.hpp"

#include "SceneRenderer.hpp"
#include <Luna/Runtime/Log.hpp>
#include <Luna/Runtime/Thread.hpp>
#include <Luna/Runtime/Time.hpp>
#include <Luna/Runtime/Profiler.hpp>
#include <Luna/Window/Event.hpp>
#include <Luna/GUIWindow/GUIWindow.hpp>
#include <Luna/VG/VG.hpp>

namespace Luna
{
    MainEditor* g_main_editor;

    namespace
    {
#if defined(LUNA_PLATFORM_MACOS)
        constexpr Window::application_menu_item_id_t MENU_ITEM_SAVE_ALL = 1;
        constexpr Window::application_menu_item_id_t MENU_ITEM_UNDO = 2;
        constexpr Window::application_menu_item_id_t MENU_ITEM_REDO = 3;
        constexpr Window::application_menu_item_id_t MENU_ITEM_ASSET_BROWSER_1 = 101;
        constexpr Window::application_menu_item_id_t MENU_ITEM_ASSET_BROWSER_2 = 102;
        constexpr Window::application_menu_item_id_t MENU_ITEM_ASSET_BROWSER_3 = 103;
        constexpr Window::application_menu_item_id_t MENU_ITEM_ASSET_BROWSER_4 = 104;
        constexpr Window::application_menu_item_id_t MENU_ITEM_MEMORY_PROFILER = 105;

        Window::ApplicationMenuItemDesc menu_command(const c8* title,
            Window::application_menu_item_id_t id, KeyCode shortcut_key = KeyCode::unknown,
            Window::KeyModifierFlag shortcut_modifiers = Window::KeyModifierFlag::none)
        {
            Window::ApplicationMenuItemDesc desc;
            desc.title = title;
            desc.id = id;
            desc.shortcut_key = shortcut_key;
            desc.shortcut_modifiers = shortcut_modifiers;
            return desc;
        }

        Window::ApplicationMenuItemDesc standard_menu_command(Window::ApplicationMenuItemRole role,
            KeyCode shortcut_key = KeyCode::unknown,
            Window::KeyModifierFlag shortcut_modifiers = Window::KeyModifierFlag::none)
        {
            Window::ApplicationMenuItemDesc desc;
            desc.role = role;
            desc.shortcut_key = shortcut_key;
            desc.shortcut_modifiers = shortcut_modifiers;
            return desc;
        }

        Window::ApplicationMenuItemDesc menu_separator()
        {
            Window::ApplicationMenuItemDesc desc;
            desc.type = Window::ApplicationMenuItemType::separator;
            return desc;
        }

        Window::ApplicationMenuItemDesc menu_submenu(const c8* title,
            Span<const Window::ApplicationMenuItemDesc> children,
            Window::ApplicationMenuItemRole role = Window::ApplicationMenuItemRole::none)
        {
            Window::ApplicationMenuItemDesc desc;
            desc.type = Window::ApplicationMenuItemType::submenu;
            desc.role = role;
            desc.title = title;
            desc.children = children;
            return desc;
        }

        Window::ApplicationMenuItemState menu_item_state(bool enabled, bool checked = false)
        {
            Window::ApplicationMenuItemState state;
            state.enabled = enabled;
            state.check_state = checked ? Window::ApplicationMenuItemCheckState::checked :
                Window::ApplicationMenuItemCheckState::none;
            return state;
        }
#else

        GUI::LayoutConfig fixed_height_layout(f32 height)
        {
            GUI::LayoutConfig layout;
            layout.width.kind = GUI::SizeKind::percent;
            layout.width.value = 1.0f;
            layout.height.kind = GUI::SizeKind::fixed;
            layout.height.value = height;
            return layout;
        }
#endif

        GUI::LayoutConfig fill_layout()
        {
            GUI::LayoutConfig layout;
            layout.width.kind = GUI::SizeKind::percent;
            layout.width.value = 1.0f;
            layout.height.kind = GUI::SizeKind::percent;
            layout.height.value = 1.0f;
            layout.flex_grow = 1.0f;
            return layout;
        }
    }

#if !defined(LUNA_PLATFORM_MACOS)
    void MainEditor::draw_main_menu_bar(GUI::IContext* context, const RectF& rect)
    {
        luassert(context);
        context->push_data_scope(context->make_id("studio_menu_bar"));
        GUI::ElementHandle menu_bar = EditorGUI::begin_menu_bar(context, context->make_id("bar"), "Main Menu Bar",
            fixed_height_layout(rect.height));
        GUI::ElementHandle save_all_item;
        if(EditorGUI::begin_menu(context, context->make_id("file"), "File"))
        {
            save_all_item = EditorGUI::menu_item(context, context->make_id("save_all"), "Save All");
            lupanic_if_failed(EditorGUI::end_menu(context, RectF(0.0f, 0.0f, 190.0f, 40.0f)));
        }

        GUI::ElementHandle undo_item;
        GUI::ElementHandle redo_item;
        if(EditorGUI::begin_menu(context, context->make_id("edit"), "Edit"))
        {
            EditorGUI::MenuItemDesc undo_desc;
            undo_desc.shortcut = "Ctrl+Z";
            undo_desc.enabled = can_undo();
            undo_item = EditorGUI::menu_item(context, context->make_id("undo"), "Undo", false, undo_desc);
            EditorGUI::MenuItemDesc redo_desc;
            redo_desc.shortcut = "Ctrl+Shift+Z";
            redo_desc.enabled = can_redo();
            redo_item = EditorGUI::menu_item(context, context->make_id("redo"), "Redo", false, redo_desc);
            lupanic_if_failed(EditorGUI::end_menu(context, RectF(0.0f, 0.0f, 230.0f, 70.0f)));
        }

        if(EditorGUI::begin_menu(context, context->make_id("view"), "View"))
        {
            for(usize i = 0; i < 4; ++i)
            {
                c8 buf[32];
                snprintf(buf, 32, "Asset Browser %u", (u32)i);
                EditorGUI::menu_item(context, context->make_id((GUI::id_t)(100 + i)), buf,
                    &m_asset_browsers_enabled[i]);
            }
            EditorGUI::menu_item(context, context->make_id("memory_profiler"), "Memory Profiler",
                &m_memory_profiler_window_enabled);
            lupanic_if_failed(EditorGUI::end_menu(context, RectF(0.0f, 0.0f, 230.0f, 160.0f)));
        }
        EditorGUI::end_menu_bar(context, menu_bar);
        if(EditorGUI::is_item_clicked(context, save_all_item))
        {
            auto _ = save_all();
        }
        if(EditorGUI::is_item_clicked(context, undo_item))
        {
            undo();
        }
        if(EditorGUI::is_item_clicked(context, redo_item))
        {
            redo();
        }
        context->pop_data_scope();
    }
#endif

    bool MainEditor::draw_asset_editor(IAssetEditor* editor, GUI::IContext* context, const GUI::LayoutConfig& layout)
    {
        if(!editor || !context)
        {
            return false;
        }
        editor->on_render(context, layout);
        return true;
    }

    bool MainEditor::confirm_exit()
    {
        if(!has_any_unsaved_changes())
        {
            return true;
        }
        constexpr usize SAVE_BUTTON_INDEX = 0;
        constexpr usize CANCEL_BUTTON_INDEX = 2;
        auto r = Window::message_box("Save changes before closing the current project?", APP_NAME,
            {"Save", "Don't Save", "Cancel"}, Window::MessageBoxIcon::question,
            SAVE_BUTTON_INDEX, CANCEL_BUTTON_INDEX);
        if(failed(r) || r.get() == CANCEL_BUTTON_INDEX)
        {
            return false;
        }
        if(r.get() == SAVE_BUTTON_INDEX)
        {
            return succeeded(save_all());
        }
        return true;
    }

#if defined(LUNA_PLATFORM_MACOS)
    RV MainEditor::install_application_menu()
    {
        Window::ApplicationMenuItemDesc app_items[] =
        {
            standard_menu_command(Window::ApplicationMenuItemRole::about),
            menu_separator(),
            menu_submenu(nullptr, {}, Window::ApplicationMenuItemRole::services),
            menu_separator(),
            standard_menu_command(Window::ApplicationMenuItemRole::hide,
                KeyCode::h, Window::KeyModifierFlag::system),
            standard_menu_command(Window::ApplicationMenuItemRole::hide_others,
                KeyCode::h, Window::KeyModifierFlag::system | Window::KeyModifierFlag::alt),
            standard_menu_command(Window::ApplicationMenuItemRole::show_all),
            menu_separator(),
            standard_menu_command(Window::ApplicationMenuItemRole::quit,
                KeyCode::q, Window::KeyModifierFlag::system),
        };

        Window::ApplicationMenuItemDesc file_items[] =
        {
            menu_command("Save All", MENU_ITEM_SAVE_ALL, KeyCode::s,
                Window::KeyModifierFlag::system | Window::KeyModifierFlag::alt),
        };
        file_items[0].state = menu_item_state(has_any_unsaved_changes());

        Window::ApplicationMenuItemDesc edit_items[] =
        {
            menu_command("Undo", MENU_ITEM_UNDO, KeyCode::z, Window::KeyModifierFlag::system),
            menu_command("Redo", MENU_ITEM_REDO, KeyCode::z,
                Window::KeyModifierFlag::system | Window::KeyModifierFlag::shift),
        };
        edit_items[0].state = menu_item_state(can_undo());
        edit_items[1].state = menu_item_state(can_redo());

        Window::ApplicationMenuItemDesc view_items[] =
        {
            menu_command("Asset Browser 0", MENU_ITEM_ASSET_BROWSER_1),
            menu_command("Asset Browser 1", MENU_ITEM_ASSET_BROWSER_2),
            menu_command("Asset Browser 2", MENU_ITEM_ASSET_BROWSER_3),
            menu_command("Asset Browser 3", MENU_ITEM_ASSET_BROWSER_4),
            menu_command("Memory Profiler", MENU_ITEM_MEMORY_PROFILER),
        };
        for(usize i = 0; i < 4; ++i)
        {
            view_items[i].state = menu_item_state(true, m_asset_browsers_enabled[i]);
        }
        view_items[4].state = menu_item_state(true, m_memory_profiler_window_enabled);

        Window::ApplicationMenuItemDesc main_items[] =
        {
            menu_submenu(APP_NAME, Span<const Window::ApplicationMenuItemDesc>(app_items, 9)),
            menu_submenu("File", Span<const Window::ApplicationMenuItemDesc>(file_items, 1)),
            menu_submenu("Edit", Span<const Window::ApplicationMenuItemDesc>(edit_items, 2)),
            menu_submenu("View", Span<const Window::ApplicationMenuItemDesc>(view_items, 5)),
            menu_submenu(nullptr, {}, Window::ApplicationMenuItemRole::window_menu),
            menu_submenu(nullptr, {}, Window::ApplicationMenuItemRole::help_menu),
        };
        Window::ApplicationMenuDesc desc;
        desc.items = Span<const Window::ApplicationMenuItemDesc>(main_items, 6);
        lutry
        {
            luexp(Window::set_application_menu(desc));
            m_application_menu_save_all_enabled = file_items[0].state.enabled;
            m_application_menu_undo_enabled = edit_items[0].state.enabled;
            m_application_menu_redo_enabled = edit_items[1].state.enabled;
            for(usize i = 0; i < 4; ++i)
            {
                m_application_menu_asset_browsers_checked[i] = m_asset_browsers_enabled[i];
            }
            m_application_menu_memory_profiler_checked = m_memory_profiler_window_enabled;
        }
        lucatchret;
        return ok;
    }

    RV MainEditor::update_application_menu_state()
    {
        lutry
        {
            bool save_all_enabled = has_any_unsaved_changes();
            if(save_all_enabled != m_application_menu_save_all_enabled)
            {
                luexp(Window::set_application_menu_item_state(MENU_ITEM_SAVE_ALL,
                    menu_item_state(save_all_enabled)));
                m_application_menu_save_all_enabled = save_all_enabled;
            }
            bool undo_enabled = can_undo();
            if(undo_enabled != m_application_menu_undo_enabled)
            {
                luexp(Window::set_application_menu_item_state(MENU_ITEM_UNDO, menu_item_state(undo_enabled)));
                m_application_menu_undo_enabled = undo_enabled;
            }
            bool redo_enabled = can_redo();
            if(redo_enabled != m_application_menu_redo_enabled)
            {
                luexp(Window::set_application_menu_item_state(MENU_ITEM_REDO, menu_item_state(redo_enabled)));
                m_application_menu_redo_enabled = redo_enabled;
            }
            for(usize i = 0; i < 4; ++i)
            {
                if(m_asset_browsers_enabled[i] != m_application_menu_asset_browsers_checked[i])
                {
                    luexp(Window::set_application_menu_item_state(MENU_ITEM_ASSET_BROWSER_1 + i,
                        menu_item_state(true, m_asset_browsers_enabled[i])));
                    m_application_menu_asset_browsers_checked[i] = m_asset_browsers_enabled[i];
                }
            }
            if(m_memory_profiler_window_enabled != m_application_menu_memory_profiler_checked)
            {
                luexp(Window::set_application_menu_item_state(MENU_ITEM_MEMORY_PROFILER,
                    menu_item_state(true, m_memory_profiler_window_enabled)));
                m_application_menu_memory_profiler_checked = m_memory_profiler_window_enabled;
            }
        }
        lucatchret;
        return ok;
    }
#endif

    RV MainEditor::init(const Path& project_path)
    {
        lutry
        {
            set_log_to_platform_enabled(true);

            MemoryProfilerCallback memory_profiler_callback;
            memory_profiler_callback.m_profiler = &m_memory_profiler;
            m_memory_profiler_callback_handle = register_profiler_callback(memory_profiler_callback);

            char title[256];
            auto name = project_path.filename();

            luset(m_job_scheduler, JobSystem::new_job_scheduler());

            // Mount Data folder.
            auto mount_path = project_path;
            mount_path.push_back("Data");
            lulet(file_system, VFS::new_native_file_system(mount_path.encode(PathSeparator::system_preferred).c_str()));
            luexp(VFS::mount(file_system, "/"));

            // Load all asset metadata.
            luexp(Asset::load_assets_meta("/"));

            // Create window and render objects.
            snprintf(title, 256, "%s - %s", name.c_str(), APP_NAME);
            luset(m_window, Window::new_window(title));

            Window::set_event_handler([](object_t event, void* userdata){
                MainEditor* editor = (MainEditor*)userdata;
                GUIWindow::handle_window_event(event, editor->m_window, editor->m_gui);
#if defined(LUNA_PLATFORM_MACOS)
                if(auto e = cast_object<Window::ApplicationMenuItemInvokedEvent>(event))
                {
                    switch(e->item_id)
                    {
                    case MENU_ITEM_SAVE_ALL:
                    {
                        auto _ = editor->save_all();
                        break;
                    }
                    case MENU_ITEM_UNDO:
                        if(editor->can_undo()) editor->undo();
                        break;
                    case MENU_ITEM_REDO:
                        if(editor->can_redo()) editor->redo();
                        break;
                    case MENU_ITEM_ASSET_BROWSER_1:
                    case MENU_ITEM_ASSET_BROWSER_2:
                    case MENU_ITEM_ASSET_BROWSER_3:
                    case MENU_ITEM_ASSET_BROWSER_4:
                    {
                        usize index = (usize)(e->item_id - MENU_ITEM_ASSET_BROWSER_1);
                        editor->m_asset_browsers_enabled[index] = !editor->m_asset_browsers_enabled[index];
                        break;
                    }
                    case MENU_ITEM_MEMORY_PROFILER:
                        editor->m_memory_profiler_window_enabled = !editor->m_memory_profiler_window_enabled;
                        break;
                    default:
                        break;
                    }
                }
                if(auto e = cast_object<Window::ApplicationRequestQuitEvent>(event))
                {
                    e->do_quit = editor->confirm_exit();
                }
#endif
                if(auto e = cast_object<Window::WindowRequestCloseEvent>(event))
                {
                    if(e->window == editor->m_window)
                    {
                        e->do_close = editor->confirm_exit();
                    }
                }
            }, this);

            luset(m_swap_chain, g_env->device->new_swap_chain(g_env->graphics_queue, m_window,
                RHI::SwapChainDesc({0, 0, 2, RHI::Format::bgra8_unorm, true, RHI::ColorSpace::srgb})));
            luset(m_cmdbuf, g_env->device->new_command_buffer(g_env->graphics_queue));
            m_gui = GUI::new_context();
            EditorGUI::register_style_schemas(m_gui);
            luexp(m_gui->register_font(Name("default"), Font::get_default_font()));
            EditorGUI::DefaultStyleDesc style_desc;
            style_desc.input_mode = EditorGUI::InputMode::pointer;
            EditorGUI::set_default_style(m_gui, style_desc);
            luset(m_gui_renderer, GUI::new_renderer(g_env->device));

            // Create asset browser instance.
            for (usize i = 0; i < 4; ++i)
            {
                Ref<AssetBrowser> browser = new_object<AssetBrowser>();
                browser->m_editor = this;
                //browser->m_index = m_next_asset_browser_index;
                //++m_next_asset_browser_index;
                browser->m_path = "/";
                auto his_path = browser->m_path;
                browser->m_histroy_paths.push_back(his_path);
                m_asset_browsers[i] = browser;
            }

            // Register types.

            Meta::register_Studio_types();
            register_components();

            luexp(register_static_texture_asset_type());
            register_texture_editor();
            register_texture_importer();
            register_static_mesh_asset_type();
            register_static_mesh_importer();
            
            register_material_asset_type();
            register_material_editor();
            register_model_asset_type();
            register_model_editor();

            register_scene_asset_type();
            luexp(register_scene_editor());

            g_env->new_asset_types.insert(get_material_asset_type());
            g_env->new_asset_types.insert(get_model_asset_type());
            g_env->new_asset_types.insert(get_scene_asset_type());

            luexp(register_sky_box_pass());
            luexp(register_wireframe_pass());
            luexp(register_geometry_pass());
            luexp(register_deferred_lighting_pass());
            luexp(register_bloom_pass());
            luexp(register_tone_mapping_pass());
            luexp(register_buffer_visualization_pass());

            register_enum_type<SceneRendererMode>();

#if defined(LUNA_PLATFORM_MACOS)
            luexp(install_application_menu());
#endif
        }
        lucatchret;
        return ok;
    }

    RV MainEditor::update()
    {
        lupanic_if_failed(Window::process_events(0));

#if defined(LUNA_PLATFORM_MACOS)
        if(Window::is_application_quit_requested())
        {
            m_exiting = true;
            return ok;
        }
#endif
        if (m_window->is_closed())
        {
            m_exiting = true;
            return ok;
        }
#if defined(LUNA_PLATFORM_MACOS)
        {
            RV r = update_application_menu_state();
            if(failed(r)) return r;
        }
#endif
        if (m_window->is_minimized())
        {
            sleep(100);
            return ok;
        }

        lutry
        {
            // Recreate the back buffer if needed.
            auto sz = m_window->get_framebuffer_size();
            if (sz.x && sz.y && (sz.x != m_main_window_width || sz.y != m_main_window_height))
            {
                luexp(m_swap_chain->reset({sz.x, sz.y, 2, RHI::Format::unknown, true}));
                m_main_window_width = sz.x;
                m_main_window_height = sz.y;
            }

            sz = m_window->get_size();
            UInt2U framebuffer_size = m_window->get_framebuffer_size();
            GUI::FrameDesc gui_frame;
            gui_frame.logical_size = Float2U((f32)sz.x, (f32)sz.y);
            gui_frame.render_size = framebuffer_size;
            gui_frame.time = (f64)get_ticks() / get_ticks_per_second();
            gui_frame.delta_time = m_gui->get_generation() ? (f32)(gui_frame.time - m_gui->get_frame_desc().time) : 0.0f;
            GUIWindow::update_input(m_window, m_gui);
            m_gui->begin_frame(gui_frame);

            RectF screen_rect(0.0f, 0.0f, (f32)sz.x, (f32)sz.y);
#if !defined(LUNA_PLATFORM_MACOS)
            constexpr f32 menu_height = 34.0f;
            RectF menu_rect(0.0f, 0.0f, (f32)sz.x, min(menu_height, (f32)sz.y));
#endif

            m_gui->push_layer(m_gui->make_id("studio_root_layer"), Float2U(0.0f));
            GUI::ElementHandle root = EditorGUI::begin_v_layout(m_gui, m_gui->make_id("studio_root"), "Studio Root");
#if !defined(LUNA_PLATFORM_MACOS)
            draw_main_menu_bar(m_gui, menu_rect);
#endif

            GUI::ElementHandle dock_space = EditorGUI::begin_dock_space(m_gui, m_gui->make_id("studio_dock_space"),
                "Studio DockSpace", fill_layout());
            for (usize i = 0; i < 4; ++i)
            {
                if (m_asset_browsers_enabled[i])
                {
                    m_asset_browsers[i]->render(m_gui, &m_asset_browsers_enabled[i]);
                }
            }

            if(m_memory_profiler_window_enabled)
            {
                m_memory_profiler.render(m_gui, fill_layout());
            }

            // Draw Editors.
            auto iter = m_editors.begin();
            while (iter != m_editors.end())
            {
                if ((*iter)->closed())
                {
                    iter = m_editors.erase(iter);
                }
                else
                {
                    draw_asset_editor(iter->get(), m_gui, fill_layout());
                    ++iter;
                }
            }
            EditorGUI::end_dock_space(m_gui);
            EditorGUI::end_v_layout(m_gui, root, GUI::FlexLayoutDesc());
            m_gui->pop_layer();
            luexp(EditorGUI::layout_tree(m_gui, root, screen_rect));
            m_gui->route_input();
            EditorGUI::ResolveResult resolved = EditorGUI::resolve_interactions(m_gui);
            if(resolved.relayout_requested)
            {
                luexp(EditorGUI::layout_tree(m_gui, root, screen_rect));
            }
            luexp(GUIWindow::update_text_input(m_window, m_gui));
            luexp(m_gui->generate_draw_commands());
            lulet(back_buffer, m_swap_chain->get_current_back_buffer());
            Float4U clear_color = m_gui->get_style_value(Name(EditorGUI::DEFAULT_STYLE_NAME), Name("gui.canvas"),
                GUI::style_f32x4(Float4U(0.92f, 0.93f, 0.92f, 1.0f))).number;
            GUI::RenderTargetDesc target(back_buffer);
            target.color_load_op = RHI::LoadOp::clear;
            target.color_clear_value = clear_color;
            target.color_final_state = RHI::TextureStateFlag::present;
            luexp(m_gui_renderer->render(m_gui, m_cmdbuf, target));
            luexp(m_cmdbuf->submit({}, {}, true));
            m_cmdbuf->wait();
            luexp(m_cmdbuf->reset());
            luexp(m_swap_chain->present());
        }
        lucatchret;
        return ok;
    }
    void MainEditor::close()
    {
#if defined(LUNA_PLATFORM_MACOS)
        auto _ = Window::reset_application_menu();
#endif
        Window::set_event_handler(nullptr, nullptr);
        unregister_profiler_callback(m_memory_profiler_callback_handle);
        // Destroying the scheduler waits for all asynchronous asset loads before the
        // asset registry is closed by run_main_editor.
        m_job_scheduler.reset();
    }
    RV MainEditor::save_all()
    {
        RV ret = ok;
        for(auto& asset : m_assets_version)
        {
            if(asset.second.edit_version != asset.second.save_version)
            {
                auto r = save_asset(asset.first);
                if(failed(r))
                {
                    ret = r;
                    String errmsg;
                    strprintf(errmsg, "Failed to save asset %s: %s", Asset::get_asset_path(asset.first).encode().c_str(), explain(r.errcode()));
                    auto _ = Window::message_box(errmsg.c_str(), APP_NAME, {"OK"}, Window::MessageBoxIcon::error);
                }
            }
        }
        return ret;
    }
    void MainEditor::execute(Operation* op)
    {
        luassert(op);
        op->execute();
        while(m_operations_stack_top < m_operations_stack.size())
        {
            m_operations_stack.pop_back();
        }
        // Keep memory usage reasonable for undo history.
        while(m_operations_stack.size() > 256)
        {
            m_operations_stack.pop_front();
        }
        m_operations_stack.push_back(op);
        m_operations_stack_top = m_operations_stack.size();
    }
    void MainEditor::undo()
    {
        luassert(can_undo());
        m_operations_stack[m_operations_stack_top - 1]->revert();
        m_operations_stack_top -= 1;
    }
    void MainEditor::redo()
    {
        luassert(can_redo());
        m_operations_stack[m_operations_stack_top]->execute();
        m_operations_stack_top += 1;
    }
    RV MainEditor::save_asset(Asset::asset_t asset)
    {
        lutry
        {
            luexp(Asset::save_asset_data_unit(asset, Name()));
            mark_asset_as_saved(asset);
        }
        lucatchret;
        return ok;
    }

    void register_components()
    {
        register_enum_type<CameraType>();
        set_serializable<CameraType>();
        
        register_struct_type<Camera>();
        set_serializable<Camera>();
        g_env->component_types.insert(typeof<Camera>());
        set_property_attribute(typeof<Camera>(), "fov", "radian", true);
        set_property_attribute(typeof<Camera>(), "fov", "gui_min", (f64)deg_to_rad(60));
        set_property_attribute(typeof<Camera>(), "fov", "gui_max", (f64)deg_to_rad(160));
        set_property_attribute(typeof<Camera>(), "aspect_ratio", "hide", true);
        
        register_struct_type<ActorRef>();
        set_serializable<ActorRef>();

        register_struct_type<ActorInfo>();

        register_struct_type<Transform>();
        set_serializable<Transform>();

        register_enum_type<LightType>();

        set_serializable<LightType>();

        register_struct_type<Light>();
        set_serializable<Light>();
        g_env->component_types.insert(typeof<Light>());

        set_property_attribute(typeof<Light>(), "intensity", "color_gui", true);

        register_struct_type<ModelRenderer>();
        set_serializable<ModelRenderer>();
        g_env->component_types.insert(typeof<ModelRenderer>());

        register_struct_type<SceneSettings>();
        set_serializable<SceneSettings>();
        g_env->scene_component_types.insert(typeof<SceneSettings>());
        set_property_attribute(typeof<SceneSettings>(), "environment_color", "color_gui", true);
        set_property_attribute(typeof<SceneSettings>(), "exposure", "gui_min", (f64)0.00001f);
        set_property_attribute(typeof<SceneSettings>(), "exposure", "gui_max", (f64)1.0f);
        set_property_attribute(typeof<SceneSettings>(), "bloom_threshold", "gui_min", (f64)0.0f);
        set_property_attribute(typeof<SceneSettings>(), "bloom_threshold", "gui_max", (f64)10.0f);
        set_property_attribute(typeof<SceneSettings>(), "bloom_intensity", "gui_min", (f64)0.0f);
        set_property_attribute(typeof<SceneSettings>(), "bloom_intensity", "gui_max", (f64)2.0f);
    }

    void run_main_editor(const Path& project_path)
    {
        register_struct_type<Operation>();
        register_struct_type<AssetEditingOp>(typeof<Operation>());
        register_struct_type<DiffAssetEditingOp>(typeof<AssetEditingOp>());

        Ref<MainEditor> main_editor = new_object<MainEditor>();
        g_main_editor = main_editor;
        if (!main_editor)
        {
            return;
        }
        lutry
        {
            luexp(main_editor->init(project_path));
            while (!main_editor->m_exiting)
            {
                luexp(main_editor->update());
            }
        }
        lucatch
        {
            String error_message = explain(luerr);
            main_editor->close();
            g_main_editor = nullptr;
            Asset::close();
            auto _ = Window::message_box(error_message.c_str(), "Editor Crashed.", {"OK"}, Window::MessageBoxIcon::error);
            return;
        }
        main_editor->close();
        g_main_editor = nullptr;
        Asset::close();
    }

    R<GUI::paint_order_id_t> draw_asset_tile(GUI::IContext* context, Asset::asset_t asset,
        const RectF& draw_rect, GUI::paint_order_id_t paint_order_id)
    {
        luassert(context);
        if(asset)
        {
            auto asset_type = Asset::get_asset_type(asset);
            auto iter = g_env->editor_types.find(asset_type);
            if(iter != g_env->editor_types.end())
            {
                if(iter->second.on_draw_tile_gui)
                {
                    return iter->second.on_draw_tile_gui(context, iter->second.userdata.get(), asset,
                        draw_rect, paint_order_id);
                }
                else
                {
                    GUI::DrawCommand command;
                    command.type = GUI::DrawCommandType::text;
                    command.rect = draw_rect;
                    command.color = Float4U(1.0f);
                    command.font_size = 16.0f;
                    command.horizontal_alignment = VG::TextAlignment::center;
                    command.vertical_alignment = VG::TextAlignment::center;
                    command.text = asset_type.c_str();
                    context->draw(command, paint_order_id);
                }
                return paint_order_id;
            }
            GUI::DrawCommand command;
            command.type = GUI::DrawCommandType::text;
            command.rect = draw_rect;
            command.color = Float4U(1.0f);
            command.font_size = 16.0f;
            command.horizontal_alignment = VG::TextAlignment::center;
            command.vertical_alignment = VG::TextAlignment::center;
            command.text = asset_type.c_str();
            context->draw(command, paint_order_id);
        }
        return paint_order_id;
    }

    namespace
    {
        void draw_relative_tile_text(GUI::IContext* context, const RectF& relative_rect, const c8* text,
            GUI::paint_order_id_t paint_order_id)
        {
            GUI::DrawCommand command;
            command.type = GUI::DrawCommandType::text;
            command.rect_reference = GUI::DrawCommandRectReference::element;
            command.rect = relative_rect;
            command.color = Float4U(1.0f);
            command.font_size = 16.0f;
            command.horizontal_alignment = VG::TextAlignment::center;
            command.vertical_alignment = VG::TextAlignment::center;
            command.text = text ? text : "";
            context->draw(command, paint_order_id);
        }
    }

    R<GUI::paint_order_id_t> draw_asset_tile_preview(GUI::IContext* context, Asset::asset_t asset,
        const RectF& relative_rect, GUI::paint_order_id_t paint_order_id)
    {
        luassert(context);
        if(asset)
        {
            auto asset_type = Asset::get_asset_type(asset);
            auto iter = g_env->editor_types.find(asset_type);
            if(iter != g_env->editor_types.end())
            {
                if(iter->second.on_draw_tile_preview_gui)
                {
                    return iter->second.on_draw_tile_preview_gui(context, iter->second.userdata.get(), asset,
                        relative_rect, paint_order_id);
                }
                else
                {
                    draw_relative_tile_text(context, relative_rect, asset_type.c_str(), paint_order_id);
                }
                return paint_order_id;
            }
            draw_relative_tile_text(context, relative_rect, asset_type.c_str(), paint_order_id);
        }
        return paint_order_id;
    }
}
