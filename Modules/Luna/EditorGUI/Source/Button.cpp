/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Button.cpp
* @author JXMaster
* @date 2026/7/13
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_EDITOR_GUI_API LUNA_EXPORT
#include "Internal.hpp"

namespace Luna
{
    namespace EditorGUI
    {
        namespace Internal
        {
            struct ButtonData
            {
                bool enabled = true;
                ButtonVisualState* state = nullptr;
            };

            static Float4U mix_color(const Float4U& a, const Float4U& b, f32 factor)
            {
                return a + (b - a) * clamp(factor, 0.0f, 1.0f);
            }

            static R<GUI::paint_order_id_t> draw_button(GUI::IContext* context,
                const GUI::ElementHandle& element, GUI::DrawPhase,
                GUI::paint_order_id_t paint_order_id, void* userdata)
            {
                ButtonData* data = (ButtonData*)userdata;
                if(!data) return paint_order_id;
                const f32 active = data->enabled && data->state ? data->state->active.value : 0.0f;
                const f32 radius = style_scalar(context, element, "gui.button.radius", 4.0f);
                const Float2U shadow_offset = style_vector2(context, element, "gui.shadow.offset", Float2U(3.0f));
                const f32 shadow_softness = style_scalar(context, element, "gui.shadow.softness", 5.0f);
                RoundedRectEffect outer_effects[3];
                u32 num_outer_effects = 0;
                if(data->enabled && active < 0.999f)
                {
                    RoundedRectEffect& dark = outer_effects[num_outer_effects++];
                    dark.shadow = true;
                    dark.color = style_color(context, element, "gui.shadow.dark",
                        Float4U(0.0f, 0.0f, 0.0f, 0.20f));
                    dark.color.w *= 1.0f - active;
                    dark.shadow_desc.offset = shadow_offset;
                    dark.shadow_desc.softness = shadow_softness;
                    RoundedRectEffect& light = outer_effects[num_outer_effects++];
                    light.shadow = true;
                    light.color = style_color(context, element, "gui.shadow.light",
                        Float4U(1.0f, 1.0f, 1.0f, 0.80f));
                    light.color.w *= 1.0f - active;
                    light.shadow_desc.offset = Float2U(-shadow_offset.x, -shadow_offset.y);
                    light.shadow_desc.softness = shadow_softness;
                }
                Float4U color = style_color(context, element, data->enabled ? "gui.button.background" :
                    "gui.button.background_disabled", data->enabled ? Float4U(0.12f, 0.18f, 0.27f, 1.0f) :
                    Float4U(0.09f, 0.11f, 0.14f, 1.0f));
                if(data->enabled && data->state)
                {
                    color = mix_color(color, style_color(context, element, "gui.button.background_hovered",
                        Float4U(0.16f, 0.25f, 0.38f, 1.0f)), data->state->hovered.value);
                    color = mix_color(color, style_color(context, element, "gui.button.background_active",
                        Float4U(0.20f, 0.36f, 0.58f, 1.0f)), data->state->active.value);
                }
                RoundedRectEffect& border = outer_effects[num_outer_effects++];
                border.color = context->focused_element() == element.id ?
                    style_color(context, element, "gui.button.focus", Float4U(0.45f, 0.60f, 0.85f, 1.0f)) :
                    style_color(context, element, "gui.button.border", Float4U(0.24f, 0.29f, 0.35f, 1.0f));
                if(RV result = draw_rounded_rect_effects(context, element, RectF(), Float4U(), radius,
                    Span<const RoundedRectEffect>(outer_effects, num_outer_effects), paint_order_id); failed(result))
                {
                    return result.errcode();
                }

                RoundedRectEffect inner_effects[2];
                inner_effects[0].color = color;
                u32 num_inner_effects = 1;
                if(data->enabled && active > 0.001f)
                {
                    RoundedRectEffect& inset = inner_effects[num_inner_effects++];
                    inset.shadow = true;
                    inset.color = style_color(context, element, "gui.shadow.inset",
                        Float4U(0.0f, 0.0f, 0.0f, 0.22f));
                    inset.color.w *= active;
                    inset.shadow_desc.offset = Float2U(1.5f, 1.5f);
                    inset.shadow_desc.softness = 2.5f;
                    inset.shadow_desc.mode = GUI::ShadowMode::inner;
                }
                if(RV result = draw_rounded_rect_effects(context, element,
                    RectF(1.0f, 1.0f, -2.0f, -2.0f),
                    Float4U(), max(radius - 1.0f, 0.0f),
                    Span<const RoundedRectEffect>(inner_effects, num_inner_effects),
                    paint_order_id + 1); failed(result))
                {
                    return result.errcode();
                }
                return paint_order_id + 1;
            }

            static GUI::FlexLayoutDesc* configure_button_layout(GUI::IContext* context,
                const GUI::ElementHandle& element)
            {
                GUI::FlexLayoutDesc* flex = allocate_frame<GUI::FlexLayoutDesc>(context);
                flex->axis = GUI::LayoutAxis::x;
                flex->main_alignment = GUI::FlexAlignment::center;
                flex->cross_alignment = GUI::FlexAlignment::center;
                flex->main_axis_gap = style_scalar(context, element, "gui.control.content_gap", 8.0f);
                GUI::LayoutCallbackConfig callbacks;
                callbacks.algorithm = Name("gui.button");
                callbacks.measure_callback = GUI::measure_flex;
                callbacks.callback = GUI::layout_flex;
                callbacks.userdata = flex;
                context->set_layout_callback_config(element, callbacks);
                return flex;
            }
        }

        LUNA_EDITOR_GUI_API GUI::ElementHandle begin_button(GUI::IContext* context, id_t id, const c8* label,
            const GUI::LayoutConfig& layout, const ButtonDesc& desc)
        {
            luassert(context && id);
            GUI::LayoutConfig resolved_layout = layout;
            Name style = context->current_style();
            if(style.empty()) style = Name(DEFAULT_STYLE_NAME);
            Float4U padding_value = context->get_style_value(style, Name("gui.button.padding"),
                GUI::style_f32x2(Float2U(10.0f, 6.0f))).number;
            Float2U padding(padding_value.x, padding_value.y);
            if(resolved_layout.padding.x == 0.0f && resolved_layout.padding.y == 0.0f &&
                resolved_layout.padding.z == 0.0f && resolved_layout.padding.w == 0.0f)
            {
                resolved_layout.padding = Float4U(padding.x, padding.y, padding.x, padding.y);
            }
            GUI::ElementHandle element = Internal::begin_element(context, id, label ? label : "Button",
                resolved_layout);
            Internal::set_interactable(context, element, desc.enabled);
            Internal::configure_button_layout(context, element);
            Ref<Internal::ButtonVisualState> state = Internal::widget_state<Internal::ButtonVisualState>(context, id);
            Internal::ButtonData* data = Internal::allocate_frame<Internal::ButtonData>(context);
            data->enabled = desc.enabled;
            data->state = state.get();
            GUI::DrawConfig draw;
            draw.name = Name("gui.button");
            draw.callback = Internal::draw_button;
            draw.userdata = data;
            context->set_draw_config(element, draw);
            Internal::ButtonAction* action = Internal::allocate_frame<Internal::ButtonAction>(context);
            action->id = id;
            action->enabled = desc.enabled;
            action->state = state.get();
            Internal::add_action(context, Internal::ActionType::button, id, action);
            return element;
        }

        LUNA_EDITOR_GUI_API void end_button(GUI::IContext* context)
        {
            luassert(context);
            context->end_element();
        }

        LUNA_EDITOR_GUI_API GUI::ElementHandle text_button(GUI::IContext* context, id_t id, const c8* value,
            const GUI::LayoutConfig& layout, const ButtonDesc& desc)
        {
            GUI::ElementHandle element = begin_button(context, id, value, layout, desc);
            TextDesc text_desc;
            text_desc.horizontal_alignment = TextAlignment::center;
            text_desc.vertical_alignment = TextAlignment::center;
            text_desc.color = desc.enabled ? Internal::style_color(context, element, "gui.button.text", Float4U(1.0f)) :
                Internal::style_color(context, element, "gui.text.disabled", Float4U(0.48f, 0.52f, 0.58f, 1.0f));
            GUI::LayoutConfig text_layout;
            text_layout.width.kind = GUI::SizeKind::fit;
            text_layout.height.kind = GUI::SizeKind::fit;
            text(context, GUI::make_scoped_id(id, "text"), value, text_layout, text_desc);
            end_button(context);
            return element;
        }

        LUNA_EDITOR_GUI_API GUI::ElementHandle shape_button(GUI::IContext* context, id_t id, const c8* label,
            const GUI::ShapeDesc& value, const GUI::LayoutConfig& layout, const ShapeButtonDesc& desc)
        {
            ButtonDesc button_desc;
            button_desc.enabled = desc.enabled;
            GUI::ElementHandle element = begin_button(context, id, label, layout, button_desc);
            GUI::LayoutConfig shape_layout;
            shape_layout.width.kind = GUI::SizeKind::percent;
            shape_layout.width.value = 1.0f;
            shape_layout.height.kind = GUI::SizeKind::percent;
            shape_layout.height.value = 1.0f;
            shape_layout.margin = Float4U(desc.padding);
            ShapeWidgetDesc shape_desc;
            shape_desc.tint = desc.tint.w >= 0.0f ? desc.tint :
                Internal::style_color(context, element, desc.enabled ? "gui.button.text" : "gui.text.disabled",
                    desc.enabled ? Float4U(1.0f) : Float4U(0.48f, 0.52f, 0.58f, 1.0f));
            shape(context, GUI::make_scoped_id(id, "shape"), value, shape_layout, shape_desc);
            end_button(context);
            return element;
        }
    }
}
