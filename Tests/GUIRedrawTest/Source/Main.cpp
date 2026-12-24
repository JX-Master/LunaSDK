/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Main.cpp
* @author JXMaster
* @date 2026/12/11
*/
#include <Luna/GUI/GUI.hpp>
#include <Luna/Runtime/Module.hpp>
#include <Luna/Runtime/Runtime.hpp>
#include <Luna/Test/Main.hpp>
#include <cstdio>

using namespace Luna;
#define CHECK(condition) do { if(!luexpect(condition)) return false; } while(false)

namespace
{
    GUI::ElementHandle begin(GUI::IContext* context, f64 time, f32 delta_time = 0.0f)
    {
        GUI::FrameDesc frame;
        frame.logical_size = Float2U(100.0f);
        frame.render_size = UInt2U(100);
        frame.time = time;
        frame.delta_time = delta_time;
        context->begin_frame(frame);
        context->push_layer(1);
        auto root = context->begin_element(2);
        GUI::Interactable interactable;
        interactable.flags = GUI::InteractableFlag::hoverable | GUI::InteractableFlag::activatable |
            GUI::InteractableFlag::focusable;
        interactable.pointer_hit_behavior = GUI::PointerHitBehavior::target;
        context->set_interactable(root, interactable);
        context->end_element();
        context->pop_layer();
        lupanic_if_failed(context->apply_layout(root, RectF(0, 0, 100, 100)));
        return root;
    }

    bool aggregation()
    {
        auto context = GUI::new_context();
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::none);
        begin(context, 100.0);
        context->route_input();
        lupanic_if_failed(context->generate_draw_commands());
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::none);
        context->request_redraw(10.0);
        context->request_redraw(2.5);
        context->request_redraw(8.0);
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::timed);
        CHECK(context->get_redraw_request().delay == 2.5);
        // Queries and cached generation preserve the deadline relative to frame.time.
        lupanic_if_failed(context->generate_draw_commands());
        CHECK(context->get_frame_desc().time + context->get_redraw_request().delay == 102.5);
        context->request_redraw();
        context->request_redraw(0.001);
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::immediate);
        CHECK(context->get_redraw_request().delay == 0.0);
        begin(context, 1000000.0);
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::none);
        context->request_redraw(-1.0);
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::immediate);
        begin(context, 1000000.0);
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::none);
        return true;
    }

    R<GUI::paint_order_id_t> request_from_draw(GUI::IContext* context, const GUI::ElementHandle&,
        GUI::DrawPhase, GUI::paint_order_id_t order, void* userdata)
    {
        context->request_redraw(*(f64*)userdata);
        return order;
    }

    R<GUI::paint_order_id_t> fail_draw(GUI::IContext*, const GUI::ElementHandle&,
        GUI::DrawPhase, GUI::paint_order_id_t, void*)
    {
        return E_BAD_DATA;
    }

    bool callbacks_and_invalidation()
    {
        auto context = GUI::new_context();
        f64 delay = 0.75;
        auto root = begin(context, 0.0);
        GUI::DrawConfig draw;
        draw.callback = request_from_draw;
        draw.userdata = &delay;
        context->set_draw_config(root, draw);
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::none);
        lupanic_if_failed(context->generate_draw_commands());
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::timed);
        CHECK(context->get_redraw_request().delay == delay);
        context->set_style_value(Name("test"), Name("color"), GUI::style_f32(1.0f));
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::immediate);
        lupanic_if_failed(context->generate_draw_commands());
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::immediate);

        // Each mutation below starts from a generated static frame and must be visible in the same summary.
        for(u32 mutation = 0; mutation < 5; ++mutation)
        {
            root = begin(context, (f64)mutation + 1.0);
            lupanic_if_failed(context->generate_draw_commands());
            CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::none);
            context->request_redraw(10.0);
            switch(mutation)
            {
            case 0: context->set_layout_result(root, GUI::LayoutResult()); break;
            case 1: context->set_draw_config(root, GUI::DrawConfig()); break;
            case 2: context->set_layer_screen_position(1, Float2U(10.0f)); break;
            case 3: context->focus_element(root.id); break;
            case 4: context->clear_state(123); break;
            }
            CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::immediate);
        }
        root = begin(context, 10.0);
        draw.callback = fail_draw;
        context->set_draw_config(root, draw);
        CHECK(failed(context->generate_draw_commands()));
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::immediate);
        return true;
    }

    bool input_batches()
    {
        auto context = GUI::new_context();
        context->add_input_events({});
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::none);

        GUI::InputEvent down;
        down.type = GUI::InputEventType::key_down;
        down.key = KeyCode::a;
        context->add_input_event(down);
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::none);
        CHECK(context->get_input_events().empty());
        GUI::InputEvent confirm;
        confirm.type = GUI::InputEventType::navigation_confirm;
        context->add_input_event(confirm);

        auto root = begin(context, 1.0);
        auto batch = context->get_input_events();
        CHECK(batch.size() == 2 && batch[0].type == down.type && batch[1].type == confirm.type);
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::none);
        context->focus_element(root.id);
        GUI::NavigationConfig navigation;
        navigation.confirm = GUI::NavigationMode::callback;
        navigation.callback = [](GUI::IContext* gui, const GUI::NavigationRequest&, void*)
        {
            GUI::InputEvent text;
            text.type = GUI::InputEventType::text_utf8;
            text.text = "during routing";
            gui->add_input_event(text);
            return true;
        };
        context->set_navigation_config(root, navigation);
        GUI::InputEvent next[2];
        next[0] = down;
        next[0].type = GUI::InputEventType::key_up;
        next[1].type = GUI::InputEventType::text_utf8;
        next[1].text = "before routing";
        context->request_redraw(5.0);
        context->add_input_events(Span<const GUI::InputEvent>(next, 2));
        next[1].text = "changed after submission";
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::timed);
        CHECK(context->get_redraw_request().delay == 5.0);
        context->route_input();
        CHECK(context->is_key_down(down.key));
        CHECK(context->get_delivered_input_events(root.id).size() == 1);
        CHECK(context->get_input_events().data() == batch.data());
        CHECK(context->get_performance_counters().input_event_count == 2);
        GUI::InputEvent last;
        last.type = GUI::InputEventType::text_utf8;
        last.text = "after routing";
        context->add_input_event(last);
        CHECK(context->get_input_events().size() == 2);
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::timed);
        CHECK(context->get_redraw_request().delay == 5.0);

        // The host can process pending input before the component's deadline at 6.0 seconds.
        root = begin(context, 2.0);
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::none);
        context->route_input();
        CHECK(!context->is_key_down(down.key));
        auto delivered = context->get_delivered_input_events(root.id);
        CHECK(delivered.size() == 4 && delivered[0].type == GUI::InputEventType::key_up);
        CHECK(delivered[1].text.compare("before routing") == 0);
        CHECK(delivered[2].text.compare("during routing") == 0);
        CHECK(delivered[3].text.compare("after routing") == 0);
        CHECK(context->get_input_events().size() == 4);

        root = begin(context, 3.0);
        context->route_input();
        CHECK(context->get_input_events().empty());
        CHECK(context->get_delivered_input_events(root.id).empty());
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::none);

        u32 draws = 0;
        GUI::DrawConfig draw;
        draw.userdata = &draws;
        draw.callback = [](GUI::IContext*, const GUI::ElementHandle&, GUI::DrawPhase,
            GUI::paint_order_id_t order, void* userdata) -> R<GUI::paint_order_id_t>
        {
            ++*(u32*)userdata;
            return order;
        };
        context->set_draw_config(root, draw);
        lupanic_if_failed(context->generate_draw_commands());
        context->add_input_event(last);
        CHECK(context->get_redraw_request().type == GUI::RedrawRequestType::none);
        lupanic_if_failed(context->generate_draw_commands());
        CHECK(draws == 1);
        begin(context, 4.0);
        CHECK(context->get_input_events().size() == 1 && context->get_input_events()[0].text.compare(last.text) == 0);
        return true;
    }

    GUI::ElementHandle click(GUI::IContext* context, bool touch, f64 time, f32 delta_time)
    {
        GUI::InputEvent event;
        event.device_id = 1;
        event.touch_id = 1;
        event.position = Float2U(20.0f);
        event.type = touch ? GUI::InputEventType::touch_down : GUI::InputEventType::pointer_down;
        context->add_input_event(event);
        event.type = touch ? GUI::InputEventType::touch_up : GUI::InputEventType::pointer_up;
        context->add_input_event(event);
        auto root = begin(context, time, delta_time);
        context->route_input();
        return root;
    }

    bool timing(bool touch)
    {
        auto context = GUI::new_context();
        // A large epoch exposes f32 timestamp precision loss. Deliberately unrelated delta_time values
        // prove that input timing uses only the host timestamp.
        const f64 epoch = 1000000000.0;
        auto root = click(context, touch, epoch, 100.0f);
        CHECK(context->get_interaction_state(root.id).clicked);
        CHECK(!context->get_interaction_state(root.id).double_clicked);
        root = click(context, touch, epoch + 0.25, 100.0f);
        CHECK(context->get_interaction_state(root.id).double_clicked);
        CHECK(!touch || context->get_interaction_state(root.id).touch_double_clicked);
        root = click(context, touch, epoch + 600.0, 0.0f);
        CHECK(context->get_interaction_state(root.id).clicked);
        CHECK(!context->get_interaction_state(root.id).double_clicked);
        // Many updates within the same short interval must not age the click history by frame count.
        for(u32 i = 1; i <= 100; ++i) begin(context, epoch + 600.0 + (f64)i * 0.001, 10.0f);
        root = click(context, touch, epoch + 600.125, 10.0f);
        CHECK(context->get_interaction_state(root.id).double_clicked);
        // Equal timestamps deliberately freeze time regardless of delta_time.
        root = click(context, touch, epoch + 600.125, 1000.0f);
        CHECK(context->get_interaction_state(root.id).double_clicked);
        return true;
    }

    bool state_lifetimes()
    {
        auto context = GUI::new_context();
        auto data = GUI::new_context();
        begin(context, 0.0);
        lupanic_if_failed(context->set_state(1, data.object(), GUI::StateLifetime::current_frame));
        lupanic_if_failed(context->set_state(2, data.object(), GUI::StateLifetime::next_frame));
        lupanic_if_failed(context->set_state(3, data.object(), GUI::StateLifetime::context));
        begin(context, 86400.0);
        CHECK(!context->get_state(1));
        CHECK(context->get_state(2) == data.object());
        CHECK(context->get_state(3) == data.object());
        lupanic_if_failed(context->set_state(2, data.object(), GUI::StateLifetime::next_frame));
        begin(context, 864000.0);
        CHECK(context->get_state(2) == data.object());
        begin(context, 864000.0);
        CHECK(!context->get_state(2));
        CHECK(context->get_state(3) == data.object());
        return true;
    }
}

namespace
{
    Module* const g_gui_redraw_modules[] = { GUI::module_gui() };

    Test::RunConfig make_gui_redraw_run_config()
    {
        Test::RunConfig config;
        config.suite_name = "GUIRedrawTest";
        config.modules = { g_gui_redraw_modules, sizeof(g_gui_redraw_modules) / sizeof(g_gui_redraw_modules[0]) };
        return config;
    }
}

LUNA_TEST(GUIRedraw, Aggregation) { luexpect_true(aggregation()); }
LUNA_TEST(GUIRedraw, CallbacksAndInvalidation) { luexpect_true(callbacks_and_invalidation()); }
LUNA_TEST(GUIRedraw, InputBatches) { luexpect_true(input_batches()); }
LUNA_TEST(GUIRedraw, TimingFalse) { luexpect_true(timing(false)); }
LUNA_TEST(GUIRedraw, TimingTrue) { luexpect_true(timing(true)); }
LUNA_TEST(GUIRedraw, StateLifetimes) { luexpect_true(state_lifetimes()); }

LUNA_TEST_MAIN_WITH_CONFIG(make_gui_redraw_run_config())
