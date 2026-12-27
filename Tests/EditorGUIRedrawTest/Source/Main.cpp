/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Main.cpp
* @author JXMaster
* @date 2026/12/13
*/
#include <Luna/Runtime/Runtime.hpp>
#include <Luna/Runtime/Module.hpp>
#include <Luna/EditorGUI/EditorGUI.hpp>
#include <Luna/Test/Main.hpp>
#include <cmath>
#include <cstdio>

using namespace Luna;

#define CHECK(condition) do { if(!luexpect(condition)) return false; } while(false)

namespace
{
    using Request = GUI::RedrawRequestType;
    using Event = GUI::InputEventType;

    GUI::LayoutConfig control(f32 height = 40.0f)
    {
        GUI::LayoutConfig layout;
        layout.width.kind = GUI::SizeKind::percent;
        layout.width.value = 1.0f;
        layout.height.kind = GUI::SizeKind::fixed;
        layout.height.value = height;
        return layout;
    }

    struct Surface
    {
        Ref<GUI::IContext> gui = GUI::new_context();
        bool changed = false;
        UInt2U size = UInt2U(400, 300);

        Surface()
        {
            lupanic_if_failed(gui->register_font(Name("default"), Font::get_default_font()));
            EditorGUI::register_style_schemas(gui);
            EditorGUI::set_default_style(gui, EditorGUI::DefaultStyleDesc());
        }

        void send(Event type, Float2U position = Float2U(0), KeyCode key = KeyCode::esc)
        {
            GUI::InputEvent event;
            event.type = type;
            event.position = position;
            event.key = key;
            event.wheel_delta = Float2U(0, -10);
            gui->add_input_event(event);
        }

        Float2U center(GUI::id_t id)
        {
            const auto* element = gui->find_element(id);
            const auto& rect = element->layout_result.rect;
            return gui->get_layers()[element->layer].screen_position +
                Float2U(rect.offset_x + rect.width * 0.5f, rect.offset_y + rect.height * 0.5f);
        }

        void click(GUI::id_t id)
        {
            auto position = center(id);
            send(Event::pointer_down, position);
            send(Event::pointer_up, position);
        }

        bool timed(f64 delay)
        {
            auto request = gui->get_redraw_request();
            return request.type == Request::timed && std::fabs(request.delay - delay) < 0.000001;
        }

        template <typename _Build>
        Request frame(f64 now, _Build build)
        {
            GUI::FrameDesc desc;
            desc.logical_size = Float2U((f32)size.x, (f32)size.y);
            desc.render_size = size;
            desc.time = now;
            // Leave delta_time at zero to exercise the host timestamp exclusively.
            gui->begin_frame(desc);
            gui->push_layer(1);
            auto root = EditorGUI::begin_v_layout(gui, 2, "Surface");
            build();
            EditorGUI::end_v_layout(gui, root);
            gui->pop_layer();
            lupanic_if_failed(EditorGUI::layout_tree(gui, root, RectF(0, 0, desc.logical_size.x, desc.logical_size.y)));
            gui->route_input();
            auto result = EditorGUI::resolve_interactions(gui);
            changed = result.value_changed;
            if(result.relayout_requested)
                lupanic_if_failed(EditorGUI::layout_tree(gui, root, RectF(0, 0, desc.logical_size.x, desc.logical_size.y)));
            lupanic_if_failed(gui->generate_draw_commands());
            return gui->get_redraw_request().type;
        }
    };

    bool transitions()
    {
        Surface s;
        bool checked = false;
        auto build = [&]()
        {
            EditorGUI::text_button(s.gui, 10, "Button", control());
            EditorGUI::checkbox(s.gui, 11, "Check", &checked, control());
        };
        CHECK(s.frame(1.0, build) == Request::none);
        auto p = s.center(10);
        s.send(Event::pointer_move, p);
        CHECK(s.frame(3600.0, build) == Request::immediate);
        CHECK(s.frame(3600.0, build) == Request::immediate);
        CHECK(s.frame(3600.03, build) == Request::immediate);
        s.send(Event::pointer_leave);
        CHECK(s.frame(3600.04, build) == Request::immediate);
        CHECK(s.frame(3601.0, build) == Request::none);
        s.click(11);
        CHECK(s.frame(7200.0, build) == Request::immediate && checked);
        CHECK(s.frame(7201.0, build) == Request::none && checked);
        s.send(Event::pointer_move, s.center(11));
        CHECK(s.frame(7202.0, build) == Request::none);

        const c8* labels[] = {"Left", "Right"};
        i32 index = 0;
        EditorGUI::ButtonGroupDesc group;
        auto buttons = [&]()
        {
            EditorGUI::button_group(s.gui, 12, Span<const c8*>(labels, 2), &index, control(), group);
        };
        CHECK(s.frame(7300.0, buttons) == Request::none);
        index = 1;
        CHECK(s.frame(7400.0, buttons) == Request::immediate);
        CHECK(s.frame(7400.125, buttons) == Request::immediate);
        CHECK(s.frame(7400.25, buttons) == Request::none);
        group.animation_duration = 0;
        index = 0;
        CHECK(s.frame(7401.0, buttons) == Request::none);
        return true;
    }

    bool request_driven_updates()
    {
        Surface s;
        bool visible = false;
        auto build = [&]()
        {
            auto button = EditorGUI::text_button(s.gui, 10, "Button", control());
            visible = EditorGUI::set_item_tooltip(s.gui, 11, button, "Hint").id != 0;
        };
        CHECK(s.frame(0.0, build) == Request::none);
        Float2U point = s.center(10);
        s.send(Event::pointer_move, point);
        f64 now = 120.0;
        CHECK(s.frame(now, build) == Request::immediate);
        u32 timed_updates = 0;
        for(u32 i = 0; i < 32; ++i)
        {
            auto request = s.gui->get_redraw_request();
            if(request.type == Request::none) break;
            if(request.type == Request::timed) ++timed_updates;
            now += request.type == Request::immediate ? 1.0 / 90.0 : request.delay;
            // Simulate GUIWindow sampling the stationary pointer on each real update.
            s.send(Event::pointer_move, point);
            s.frame(now, build);
        }
        CHECK(timed_updates == 1 && visible);
        CHECK(std::fabs(now - 120.35) < 0.000001);
        CHECK(s.gui->get_redraw_request().type == Request::none);
        s.send(Event::pointer_leave);
        CHECK(s.frame(360.0, build) == Request::immediate);
        CHECK(s.frame(361.0, build) == Request::none && !visible);
        return true;
    }

    bool caret_and_tooltip()
    {
        Surface s;
        String text("value");
        EditorGUI::TextInputDesc input;
        EditorGUI::TooltipDesc tip;
        tip.delay = 0.25f;
        bool visible = false;
        auto build = [&]()
        {
            EditorGUI::input_text(s.gui, 10, text, control(), input);
            auto box = EditorGUI::hit_box(s.gui, 11, control());
            visible = EditorGUI::set_item_tooltip(s.gui, 12, box, "Hint", tip).id != 0;
        };
        CHECK(s.frame(1.0, build) == Request::none);
        s.click(10);
        s.frame(100.0, build);
        CHECK(s.timed(0.55));
        s.send(Event::pointer_move, s.center(11));
        s.frame(100.1, build);
        CHECK(!visible && s.timed(0.25));
        s.send(Event::pointer_move, s.center(11));
        s.frame(100.2, build);
        CHECK(!visible && s.timed(0.15));
        s.frame(100.35, build);
        CHECK(visible && s.timed(0.2));
        s.frame(100.55, build);
        CHECK(visible && s.timed(0.45));
        s.send(Event::pointer_leave);
        CHECK(s.frame(100.7, build) == Request::immediate);
        s.frame(100.71, build);
        CHECK(!visible && s.timed(0.29));
        s.frame(101.0, build);
        CHECK(s.timed(0.55));
        GUI::InputEvent left;
        left.type = Event::navigation_dpad;
        left.navigation_direction = GUI::NavigationDirection::left;
        s.gui->add_input_event(left);
        s.frame(101.3, build);
        CHECK(s.timed(0.55));
        s.send(Event::key_down);
        CHECK(s.frame(101.4, build) == Request::none);
        CHECK(!s.gui->focused_element() && !s.gui->get_text_input_state().active);
        input.read_only = true;
        s.click(10);
        CHECK(s.frame(102.0, build) == Request::none);
        tip.delay = 0;
        s.send(Event::pointer_move, s.center(11));
        CHECK(s.frame(103.0, build) == Request::immediate);
        CHECK(s.frame(103.01, build) == Request::none && visible);
        return true;
    }

    bool scroll_deadlines()
    {
        Surface s;
        EditorGUI::ScrollViewDesc desc;
        desc.horizontal = false;
        f32 height = 1000.0f;
        auto build = [&]()
        {
            EditorGUI::begin_scroll_view(s.gui, 10, "Scroll", control(200), desc);
            EditorGUI::text(s.gui, 11, "Content", control(height));
            EditorGUI::end_scroll_view(s.gui);
        };
        CHECK(s.frame(0.0, build) == Request::none);
        s.send(Event::pointer_move, Float2U(30, 50));
        CHECK(s.frame(20.0, build) == Request::immediate);
        s.send(Event::pointer_move, Float2U(30, 50));
        s.frame(20.2, build);
        CHECK(s.timed(0.65));
        CHECK(s.frame(20.85, build) == Request::immediate);
        CHECK(s.frame(21.1, build) == Request::none);
        s.send(Event::pointer_move, Float2U(31, 50));
        CHECK(s.frame(21.2, build) == Request::immediate);
        s.frame(21.4, build);
        CHECK(s.timed(0.65));
        // A late wake skips the entire expired fade.
        CHECK(s.frame(30.0, build) == Request::none);
        height = 40;
        s.send(Event::pointer_move, Float2U(35, 50));
        CHECK(s.frame(31.0, build) == Request::none);
        height = 1000;
        desc.scrollbar_mode = EditorGUI::ScrollBarMode::always_visible;
        s.send(Event::pointer_move, Float2U(40, 50));
        CHECK(s.frame(32.0, build) == Request::none);
        return true;
    }

    bool tree_and_tabs()
    {
        Surface s;
        bool expanded = false;
        i32 selected = 0;
        i32 content = -1;
        auto build = [&]()
        {
            expanded = EditorGUI::collapsing_header(s.gui, 10, "Details", control());
            if(expanded) EditorGUI::text(s.gui, 11, "Details", control());
            EditorGUI::begin_tab_bar(s.gui, 20, &selected, control(150));
            for(i32 i = 0; i < 2; ++i)
            {
                if(EditorGUI::begin_tab_item(s.gui, 21 + i, i ? "Second" : "First"))
                {
                    content = i;
                    EditorGUI::end_tab_item(s.gui);
                }
            }
            EditorGUI::end_tab_bar(s.gui);
        };
        CHECK(s.frame(1.0, build) == Request::none && expanded);
        s.click(10);
        CHECK(s.frame(2.0, build) == Request::immediate);
        CHECK(s.frame(2.01, build) == Request::none && !expanded);
        s.click(22);
        CHECK(s.frame(3.0, build) == Request::immediate && selected == 1 && content == 0);
        CHECK(s.frame(3.1, build) == Request::immediate && content == 1);
        CHECK(s.frame(3.5, build) == Request::none);
        selected = 9;
        content = -1;
        CHECK(s.frame(4.0, build) == Request::immediate && selected == 1 && content == -1);
        CHECK(s.frame(4.01, build) == Request::none && content == 1);
        return true;
    }

    bool menus()
    {
        Surface s;
        bool open = false;
        bool checked = false;
        bool early_query = false;
        bool activated = false;
        auto build = [&]()
        {
            auto bar = EditorGUI::begin_menu_bar(s.gui, 10, "Bar", control());
            open = EditorGUI::begin_menu(s.gui, 11, "Menu");
            if(open)
            {
                EditorGUI::menu_item(s.gui, 12, "Check", &checked);
                auto command = EditorGUI::menu_item(s.gui, 13, "Command");
                if(early_query) activated = EditorGUI::is_item_clicked(s.gui, command);
                lupanic_if_failed(EditorGUI::end_menu(s.gui, RectF(0, 0, 220, 100)));
            }
            EditorGUI::end_menu_bar(s.gui, bar);
        };
        CHECK(s.frame(0.0, build) == Request::none);
        s.click(11);
        CHECK(s.frame(1.0, build) == Request::immediate);
        CHECK(s.frame(1.01, build) == Request::none && open);
        s.click(12);
        CHECK(s.frame(2.0, build) == Request::immediate && checked);
        CHECK(s.frame(2.01, build) == Request::none && !open && checked);
        early_query = true;
        s.click(11);
        CHECK(s.frame(3.0, build) == Request::immediate);
        CHECK(s.frame(3.01, build) == Request::none && open);
        s.click(13);
        CHECK(s.frame(4.0, build) == Request::immediate && !activated);
        CHECK(s.frame(4.01, build) == Request::immediate && activated);
        CHECK(s.frame(4.02, build) == Request::none && !open);
        return true;
    }

    bool menu_navigation()
    {
        Surface s;
        bool first = false;
        bool second = false;
        bool child = false;
        auto build = [&]()
        {
            auto bar = EditorGUI::begin_menu_bar(s.gui, 10, "Bar", control());
            first = EditorGUI::begin_menu(s.gui, 11, "First");
            if(first)
            {
                EditorGUI::menu_item(s.gui, 12, "Action");
                lupanic_if_failed(EditorGUI::end_menu(s.gui, RectF(0, 0, 150, 100)));
            }
            second = EditorGUI::begin_menu(s.gui, 13, "Second");
            if(second)
            {
                child = EditorGUI::begin_menu(s.gui, 14, "Submenu");
                if(child)
                {
                    EditorGUI::menu_item(s.gui, 15, "Child");
                    lupanic_if_failed(EditorGUI::end_menu(s.gui, RectF(0, 0, 120, 80)));
                }
                EditorGUI::menu_item(s.gui, 16, "Sibling");
                lupanic_if_failed(EditorGUI::end_menu(s.gui, RectF(0, 0, 150, 100)));
            }
            EditorGUI::end_menu_bar(s.gui, bar);
        };
        CHECK(s.frame(0, build) == Request::none);
        s.click(11);
        CHECK(s.frame(1, build) == Request::immediate);
        CHECK(s.frame(1.01, build) == Request::none && first && !second);
        s.send(Event::pointer_move, s.center(13));
        CHECK(s.frame(2, build) == Request::immediate);
        CHECK(s.frame(2.01, build) == Request::none && second && !first);
        s.send(Event::pointer_move, s.center(14));
        CHECK(s.frame(3, build) == Request::immediate);
        CHECK(s.frame(3.01, build) == Request::none && child);
        s.send(Event::key_down);
        CHECK(s.frame(4, build) == Request::immediate);
        CHECK(s.frame(4.01, build) == Request::none && !child && second);
        s.send(Event::pointer_move, s.center(16));
        CHECK(s.frame(5, build) == Request::none);
        s.send(Event::pointer_move, s.center(14));
        CHECK(s.frame(6, build) == Request::immediate);
        CHECK(s.frame(6.01, build) == Request::none && child);
        s.click(15);
        CHECK(s.frame(7, build) == Request::immediate);
        CHECK(s.frame(7.01, build) == Request::none && !second && s.gui->get_layers().size() == 1);
        return true;
    }

    bool combo()
    {
        Surface s;
        i32 current = 0;
        const c8* labels[] = {"First", "Second"};
        auto build = [&]()
        {
            // Studio binds enum properties through build-local integers.
            i32 local = current;
            EditorGUI::combo(s.gui, 10, "Combo", &local, Span<const c8*>(labels, 2), control());
            current = local;
        };
        CHECK(s.frame(0, build) == Request::none);
        s.click(10);
        CHECK(s.frame(1, build) == Request::immediate);
        CHECK(s.frame(1.01, build) == Request::none && s.gui->get_layers().size() == 2);
        s.send(Event::pointer_down, Float2U(50, 85));
        s.send(Event::pointer_up, Float2U(50, 85));
        CHECK(s.frame(2, build) == Request::immediate && current == 0);
        CHECK(s.frame(2.01, build) == Request::none && current == 1 && s.gui->get_layers().size() == 1);
        s.click(10);
        CHECK(s.frame(3, build) == Request::immediate);
        CHECK(s.frame(3.01, build) == Request::none);
        s.send(Event::pointer_down, s.center(10));
        s.frame(4, build);
        s.send(Event::pointer_up, s.center(10));
        CHECK(s.frame(4.1, build) == Request::immediate);
        CHECK(s.frame(4.11, build) == Request::none && s.gui->get_layers().size() == 1);
        return true;
    }

    bool popup_and_color()
    {
        Surface s;
        s.size = UInt2U(800, 600);
        f32 color[4] = {1, 0, 0, 1};
        auto build = [&]()
        {
            EditorGUI::color_edit4(s.gui, 10, "Preview", color, control());
        };
        CHECK(s.frame(0, build) == Request::none);
        s.click(10);
        CHECK(s.frame(1, build) == Request::immediate);
        s.frame(1.01, build);
        CHECK(s.gui->get_layers().size() > 1);
        s.send(Event::key_down);
        CHECK(s.frame(2, build) == Request::immediate);
        CHECK(s.frame(2.01, build) == Request::none && s.gui->get_layers().size() == 1);
        s.click(10);
        CHECK(s.frame(3, build) == Request::immediate);
        s.frame(3.01, build);
        s.send(Event::pointer_down, Float2U(790, 590));
        CHECK(s.frame(4, build) == Request::immediate);
        CHECK(s.frame(4.01, build) == Request::none && s.gui->get_layers().size() == 1);
        EditorGUI::open_popup(s.gui, 50);
        CHECK(s.gui->get_redraw_request().type == Request::immediate);
        auto popup = [&]()
        {
            GUI::ElementHandle handle;
            if(EditorGUI::begin_popup(s.gui, 50, EditorGUI::PopupDesc(), &handle))
                lupanic_if_failed(EditorGUI::end_popup(s.gui, handle, RectF(0, 0, 200, 100)));
        };
        CHECK(s.frame(5, popup) == Request::none);
        EditorGUI::open_popup(s.gui, 50);
        CHECK(s.gui->get_redraw_request().type == Request::none);
        EditorGUI::close_popup(s.gui, 50);
        CHECK(s.gui->get_redraw_request().type == Request::immediate);
        CHECK(s.frame(6, popup) == Request::none);
        EditorGUI::close_popup(s.gui, 50);
        CHECK(s.gui->get_redraw_request().type == Request::none);
        return true;
    }

    bool stationary_pointer()
    {
        Surface s;
        i32 value = 0;
        auto build = [&]() { EditorGUI::slider_int(s.gui, 10, &value, 0, 100, control()); };
        CHECK(s.frame(0, build) == Request::none);
        Float2U point = s.center(10);
        s.send(Event::pointer_down, point);
        CHECK(s.frame(1, build) == Request::none && s.changed && value == 50);
        s.send(Event::pointer_move, point);
        CHECK(s.frame(2, build) == Request::none && !s.changed);
        return true;
    }

    bool scalar_editing()
    {
        Surface s;
        f32 value = 20;
        auto build = [&]() { EditorGUI::drag_float(s.gui, 10, &value, 0, 100, control()); };
        CHECK(s.frame(0, build) == Request::none);
        s.click(10);
        s.frame(2.0, build);
        s.click(10);
        CHECK(s.frame(2.1, build) == Request::immediate);
        s.frame(2.11, build);
        CHECK(s.timed(0.55));
        s.send(Event::key_down, Float2U(0), KeyCode::enter);
        CHECK(s.frame(3, build) == Request::immediate && value == 20);
        CHECK(s.frame(3.01, build) == Request::none);
        return true;
    }

    bool virtual_rows()
    {
        Surface s;
        bool built = false;
        f32 height = 120;
        auto build = [&]()
        {
            EditorGUI::ScrollViewDesc viewport;
            viewport.horizontal = false;
            viewport.scrollbar_mode = EditorGUI::ScrollBarMode::always_visible;
            viewport.max_scroll_delta = Float2U(0);
            EditorGUI::begin_scroll_view(s.gui, 10, "Scroll", control(height), viewport);
            EditorGUI::TableDesc desc;
            desc.fixed_row_height_mode = desc.virtualize_fixed_rows = true;
            desc.fixed_row_height = 20;
            auto table = EditorGUI::begin_table_layout(s.gui, 11, "Rows", control(1000), desc);
            built = false;
            for(u32 i = 0; i < 50; ++i)
            {
                if(EditorGUI::begin_table_row(s.gui))
                {
                    if(i == 21) built = true;
                    EditorGUI::text(s.gui, 100 + i, "Cell", control(20));
                }
                EditorGUI::end_table_row(s.gui);
            }
            EditorGUI::end_table_layout(s.gui, table);
            EditorGUI::end_scroll_view(s.gui);
        };
        CHECK(s.frame(0, build) == Request::none);
        s.send(Event::pointer_move, Float2U(40, 40));
        s.send(Event::pointer_wheel, Float2U(40, 40));
        CHECK(s.frame(1, build) == Request::immediate && !built);
        CHECK(s.frame(1.01, build) == Request::none && built);
        height = 240;
        CHECK(s.frame(2.0, build) == Request::immediate);
        CHECK(s.frame(2.01, build) == Request::none);
        return true;
    }

    bool docking()
    {
        Surface s;
        i32 visible = 0;
        auto build = [&]()
        {
            if(!visible)
            {
                EditorGUI::DockSpaceLayoutDesc layout;
                layout.root_node = 0;
                layout.nodes.resize(1);
                layout.nodes[0].tabs.push_back(11);
                layout.nodes[0].tabs.push_back(12);
                EditorGUI::set_dockspace_layout(s.gui, 10, layout);
            }
            EditorGUI::begin_dock_space(s.gui, 10, "Dock", control(240));
            for(i32 i = 11; i <= 12; ++i)
            {
                if(EditorGUI::begin_dock_panel(s.gui, i, i == 11 ? "First" : "Another title"))
                {
                    visible = i;
                    EditorGUI::end_dock_panel(s.gui);
                }
            }
            EditorGUI::end_dock_space(s.gui);
        };
        CHECK(s.frame(0, build) == Request::none && visible == 11);
        CHECK(EditorGUI::activate_dock_panel(s.gui, 10, 12));
        CHECK(s.gui->get_redraw_request().type == Request::immediate);
        CHECK(s.frame(1.0, build) == Request::immediate && visible == 12);
        CHECK(s.frame(1.1, build) == Request::immediate);
        CHECK(s.frame(2.0, build) == Request::none);
        CHECK(EditorGUI::activate_dock_panel(s.gui, 10, 12));
        CHECK(s.gui->get_redraw_request().type == Request::none);
        return true;
    }
}

namespace
{
    Module* const g_editor_gui_redraw_modules[] = { EditorGUI::module_editor_gui() };

    Test::RunConfig make_editor_gui_redraw_run_config()
    {
        Test::RunConfig config;
        config.suite_name = "EditorGUIRedrawTest";
        config.modules = { g_editor_gui_redraw_modules, sizeof(g_editor_gui_redraw_modules) / sizeof(g_editor_gui_redraw_modules[0]) };
        return config;
    }
}

LUNA_TEST(EditorGUIRedraw, Transitions) { luexpect_true(transitions()); }
LUNA_TEST(EditorGUIRedraw, RequestDrivenUpdates) { luexpect_true(request_driven_updates()); }
LUNA_TEST(EditorGUIRedraw, CaretAndTooltip) { luexpect_true(caret_and_tooltip()); }
LUNA_TEST(EditorGUIRedraw, ScrollDeadlines) { luexpect_true(scroll_deadlines()); }
LUNA_TEST(EditorGUIRedraw, TreeAndTabs) { luexpect_true(tree_and_tabs()); }
LUNA_TEST(EditorGUIRedraw, Menus) { luexpect_true(menus()); }
LUNA_TEST(EditorGUIRedraw, MenuNavigation) { luexpect_true(menu_navigation()); }
LUNA_TEST(EditorGUIRedraw, Combo) { luexpect_true(combo()); }
LUNA_TEST(EditorGUIRedraw, PopupAndColor) { luexpect_true(popup_and_color()); }
LUNA_TEST(EditorGUIRedraw, StationaryPointer) { luexpect_true(stationary_pointer()); }
LUNA_TEST(EditorGUIRedraw, ScalarEditing) { luexpect_true(scalar_editing()); }
LUNA_TEST(EditorGUIRedraw, VirtualRows) { luexpect_true(virtual_rows()); }
LUNA_TEST(EditorGUIRedraw, Docking) { luexpect_true(docking()); }

LUNA_TEST_MAIN_WITH_CONFIG(make_editor_gui_redraw_run_config())
