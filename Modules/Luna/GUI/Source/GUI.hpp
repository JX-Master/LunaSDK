/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file GUI.hpp
* @author JXMaster
* @date 2026/6/17
*/
#pragma once
#include "../GUI.hpp"
#include <Luna/Runtime/TSAssert.hpp>
#include <Luna/VG/FontAtlas.hpp>
#include "GUI.generated.hpp"

namespace Luna
{
    namespace GUI
    {
        struct StateRecord
        {
            ObjRef data;
            StateLifetime lifetime = StateLifetime::next_frame;
            u32 last_touched_generation = 0;
        };

        struct FontResource
        {
            Ref<Font::IFontFile> font;
            u32 font_index = 0;
        };

        struct TextInputRequest
        {
            id_t element_id = 0;
            i32 cursor = 0;
        };

        enum class DrawOperationType : u8
        {
            begin_element,
            end_element
        };

        struct DrawOperation
        {
            DrawOperationType type = DrawOperationType::begin_element;
            u32 index = U32_MAX;
        };

        struct ElementVisualEffectRange
        {
            u32 first_effect = 0;
            u32 num_effects = 0;
        };

        struct ElementPaintConfig
        {
            DrawConfig draw;
            ElementVisualEffectRange before_children;
            ElementVisualEffectRange after_children;
        };

        struct [[Luna::struct("{5D63E090-946C-4941-8452-F11277682199}")]] ScrollViewportHistoryState
        {
            RectF visible_rect = RectF(0.0f, 0.0f, 0.0f, 0.0f);
            u32 layout_generation = 0;
        };

        struct TouchContact
        {
            TouchState state;
            Vector<id_t> targets;
            bool tap_canceled = false;
            bool gesture_claimed = false;
        };

        struct TouchTapHistory
        {
            u64 device_id = 0;
            id_t element = 0;
            Float2U position = Float2U(0.0f);
            f64 time = -1000.0;
        };

        struct [[Luna::struct("{FA7AB346-9939-47ED-8506-6B4D5F9C5F4C}")]] Context : IContext
        {
            luiimpl();
            lutsassert_lock();

            FrameDesc m_frame_desc;
            RedrawRequest m_redraw_request;
            Vector<Layer> m_layers;
            Vector<Element> m_elements;
            Vector<LayoutCallbackConfig> m_layout_callback_configs;
            Vector<NavigationConfig> m_navigation_configs;
            Vector<ElementHitTestConfig> m_hit_test_configs;
            Vector<ElementPaintConfig> m_paint_configs;
            Vector<ElementVisualEffect> m_visual_effects;
            Vector<BackdropBlurCaptureDesc> m_backdrop_blur_captures;
            Vector<Vector<DrawOperation>> m_layer_draw_operations;
            Vector<DrawCommand> m_draw_commands;
            Vector<f32> m_recorded_sdf_shape_floats;
            Vector<f32> m_recorded_sdf_color_floats;
            Vector<f32> m_sdf_shape_floats;
            Vector<f32> m_sdf_color_floats;
            Vector<InputEvent> m_pending_input_events;
            Vector<InputEvent> m_input_events;
            Vector<u32> m_layer_stack;
            Vector<u32> m_element_stack;
            Vector<Name> m_style_stack;
            Vector<id_t> m_data_scope_stack;
            HashMap<id_t, u32, IdHash> m_element_indices;
            HashMap<id_t, StateRecord, IdHash> m_states;
            HashMap<Name, Style> m_styles;
            Vector<StyleEntrySchema> m_style_schemas;
            HashMap<Name, FontResource> m_fonts;
            ClipboardIO m_clipboard_io;
            TextInputRequest m_text_input_request;
            HashMap<id_t, InteractionState, IdHash> m_interactions;
            HashMap<id_t, Vector<InputEvent>, IdHash> m_input_deliveries;
            HashMap<id_t, Vector<RoutedInputEvent>, IdHash> m_routed_input_deliveries;
            Vector<id_t> m_hovered_elements;
            Vector<TouchContact> m_touch_contacts;
            Vector<TouchTapHistory> m_touch_taps;
            id_t m_pointer_capture_element = 0;
            Vector<id_t> m_active_elements;
            id_t m_focused_element = 0;
            id_t m_last_clicked_element = 0;
            Float2U m_pointer_position = Float2U(0.0f);
            Float2U m_pointer_delta = Float2U(0.0f);
            Float2U m_last_clicked_position = Float2U(0.0f);
            f64 m_last_clicked_time = -1000.0;
            bool m_pointer_inside = false;
            bool m_pointer_down[5] = {};
            bool m_key_down[256] = {};
            KeyModifierFlag m_key_modifiers = KeyModifierFlag::none;
            u32 m_generation = 0;
            u32 m_draw_generation_layer = INVALID_LAYER;
            u32 m_draw_generation_element = INVALID_ELEMENT;
            paint_order_id_t m_draw_generation_phase_first_paint_order_id = INVALID_PAINT_ORDER_ID;
            paint_order_id_t m_draw_generation_phase_first_barrier_paint_order_id = INVALID_PAINT_ORDER_ID;
            paint_order_id_t m_draw_generation_phase_max_paint_order_id = INVALID_PAINT_ORDER_ID;
            bool m_draw_generation_phase_has_output = false;
            bool m_draw_generation_phase_has_barrier = false;
            ResultCode m_draw_generation_error = ResultCode();
            bool m_generating_draw_commands = false;
            bool m_draw_commands_generated = false;
            PerformanceCounters m_counters;

            virtual void begin_frame(const FrameDesc& desc) override;
            virtual void request_redraw(f64 delay = 0.0) override;
            virtual RedrawRequest get_redraw_request() const override;
            virtual u32 get_generation() const override;
            virtual FrameDesc get_frame_desc() const override;
            virtual Float2U get_pointer_position() const override;
            virtual Float2U get_pointer_delta() const override;
            virtual bool is_pointer_inside() const override;
            virtual bool is_pointer_button_down(PointerButton button) const override;
            virtual bool is_key_down(KeyCode key) const override;
            virtual KeyModifierFlag get_key_modifiers() const override;
            virtual void add_input_event(const InputEvent& event) override;
            virtual void add_input_events(Span<const InputEvent> events) override;
            virtual Span<const InputEvent> get_input_events() const override;
            virtual void push_layer(id_t id, const Float2U& screen_position = Float2U(0.0f)) override;
            virtual void pop_layer() override;
            virtual Span<const Layer> get_layers() const override;
            virtual bool set_layer_screen_position(id_t id, const Float2U& screen_position) override;
            virtual bool bring_layer_to_front(id_t id) override;
            virtual void set_layer_debug_name(id_t id, const Name& name) override;
            virtual void push_data_scope(id_t id) override;
            virtual void pop_data_scope() override;
            virtual id_t current_data_scope() const override;
            virtual Span<const id_t> get_data_scope_stack() const override;
            virtual id_t make_id(id_t local_id) const override;
            virtual id_t make_id(const c8* local_name) const override;
            virtual ElementHandle begin_element(id_t id) override;
            virtual void end_element() override;
            virtual void set_layout_config(const ElementHandle& element, const LayoutConfig& config) override;
            virtual void set_layout_callback_config(const ElementHandle& element,
                const LayoutCallbackConfig& config) override;
            virtual LayoutCallbackConfig get_layout_callback_config(const ElementHandle& element) const override;
            virtual void set_layout_result(const ElementHandle& element, const LayoutResult& result) override;
            virtual RV apply_layout(const ElementHandle& root, const RectF& rect) override;
            virtual MeasureResult measure_element(const ElementHandle& element, const Float2U& available_size) override;
            virtual void set_interactable(const ElementHandle& element, const Interactable& interactable) override;
            virtual void set_navigation_config(const ElementHandle& element, const NavigationConfig& navigation) override;
            virtual NavigationConfig get_navigation_config(const ElementHandle& element) const override;
            virtual void set_hit_test_config(const ElementHandle& element, const ElementHitTestConfig& hit_test) override;
            virtual ElementHitTestConfig get_hit_test_config(const ElementHandle& element) const override;
            virtual void bind_style(const ElementHandle& element, const Name& style) override;
            virtual const Element* get_element(u32 index) const override;
            virtual Span<const Element> get_elements() const override;
            virtual const Element* find_element(id_t id) const override;
            virtual ElementHandle find_element_handle(id_t id) const override;
            virtual void set_element_debug_name(const ElementHandle& element, const Name& name) override;
            virtual void set_draw_config(const ElementHandle& element, const DrawConfig& config) override;
            virtual DrawConfig get_draw_config(const ElementHandle& element) const override;
            virtual RV set_element_visual_config(const ElementHandle& element,
                const ElementVisualConfig& config) override;
            virtual ElementVisualConfig get_element_visual_config(
                const ElementHandle& element) const override;
            virtual void set_child_paint_order_mode(const ElementHandle& element,
                ChildPaintOrderMode mode) override;
            virtual void set_backdrop_blur_capture(const ElementHandle& element,
                const BackdropBlurCaptureDesc& desc) override;
            virtual BackdropBlurCaptureDesc get_backdrop_blur_capture(
                const ElementHandle& element) const override;
            virtual RV generate_draw_commands() override;
            virtual Span<const DrawCommand> get_draw_commands() const override;
            virtual R<SDFShapeProgram> append_sdf_shape_program(Span<const f32> floats) override;
            virtual R<SDFColorProgram> append_sdf_color_program(Span<const f32> floats) override;
            virtual Span<const f32> get_sdf_shape_floats() const override;
            virtual Span<const f32> get_sdf_color_floats() const override;
            virtual void draw(const DrawCommand& command, paint_order_id_t paint_order_id) override;
            virtual RV register_font(const Name& id, Font::IFontFile* font, u32 font_index = 0) override;
            virtual FontDesc get_font(const Name& id) override;
            virtual void set_clipboard_io(const ClipboardIO& io) override;
            virtual ClipboardIO get_clipboard_io() override;
            virtual void request_text_input(const ElementHandle& element, i32 cursor) override;
            virtual TextInputState get_text_input_state() override;
            virtual void route_input() override;
            virtual ElementHandle hit_test(const Float2U& screen_position, HitTestCallback* callback = nullptr,
                void* userdata = nullptr) const override;
            virtual InteractionState get_interaction_state(id_t id) const override;
            virtual Span<const InputEvent> get_delivered_input_events(id_t id) override;
            virtual Span<const RoutedInputEvent> get_routed_input_events(id_t id) override;
            virtual void focus_element(id_t id) override;
            virtual id_t focused_element() const override;
            virtual bool navigate_default(const NavigationRequest& request) override;
            virtual void capture_pointer(id_t id) override;
            virtual void release_pointer_capture(id_t id = 0) override;
            virtual id_t captured_element() const override;
            virtual bool get_touch_state(u64 device_id, u64 touch_id, TouchState& out_state) const override;
            virtual void capture_touch(u64 device_id, u64 touch_id, id_t element_id) override;
            virtual void release_touch_capture(u64 device_id, u64 touch_id) override;
            virtual object_t get_state(id_t id) override;
            virtual RV set_state(id_t id, object_t data, StateLifetime lifetime = StateLifetime::next_frame) override;
            virtual void clear_state(id_t id) override;
            virtual void define_style(const Name& name, const Name& parent = Name()) override;
            virtual void set_style_parent(const Name& name, const Name& parent) override;
            virtual void set_style_value(const Name& style, const Name& entry, const StyleValue& value) override;
            virtual void inherit_style_entry(const Name& style, const Name& entry) override;
            virtual void unset_style_entry(const Name& style, const Name& entry) override;
            virtual void push_style(const Name& style) override;
            virtual void pop_style() override;
            virtual Name current_style() const override;
            virtual StyleValue get_style_value(const Name& style, const Name& entry, const StyleValue& default_value) override;
            virtual const Style* get_style(const Name& name) const override;
            virtual const HashMap<Name, Style>& get_styles() const override;
            virtual void register_style_entry_schema(const StyleEntrySchema& schema) override;
            virtual Span<const StyleEntrySchema> get_style_entry_schemas() override;
            virtual PerformanceCounters get_performance_counters() override;

            void prepare_touch_input();
            void route_touch_event(const InputEvent& event);
            void cancel_touch_contacts();
            void update_touch_interactions();
            void gc_states();
            void refresh_counters();
            Element* mutable_element(const ElementHandle& element);
            RV apply_layout_subtree(const ElementHandle& element);
            RV apply_element_layout(const ElementHandle& element);
            Style& get_or_create_style(const Name& name);
            InteractionState& get_or_create_interaction(id_t id);
            void mark_subtree_interaction(id_t id, bool hovered, bool active, bool focused, bool clicked, bool double_clicked);
            void deliver_input_event(id_t id, const InputEvent& event);
            void append_draw_command(u32 layer_index, u32 element_index, const DrawCommand& command,
                paint_order_id_t paint_order_id);
            RV emit_element_visual_effects(u32 layer_index, u32 element_index, DrawPhase phase,
                paint_order_id_t paint_order_id, paint_order_id_t& max_paint_order_id,
                bool& has_output);
            void reset_generated_draw_commands();
            void invalidate_draw_commands();
            RV invoke_draw_callback(u32 layer_index, u32 element_index, DrawPhase phase,
                paint_order_id_t paint_order_id, paint_order_id_t first_barrier_paint_order_id,
                paint_order_id_t& max_paint_order_id, bool& has_output, bool& has_barrier);
            bool point_hits_element(const Element& element, const Float2U& screen_position) const;
            bool element_can_focus(const Element& element) const;
            id_t focus_scope_of(id_t element_id) const;
            id_t scroll_target_of(id_t element_id) const;
            bool move_focus(bool reverse);
            bool move_focus_spatial(NavigationDirection direction);
            bool navigate(const NavigationRequest& request);
            FontDesc resolve_font(const Name& id) const;
            RectF to_screen_rect(u32 layer_index, const RectF& rect) const;
        };
    }
}
