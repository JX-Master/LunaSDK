/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Popups.cpp
* @author JXMaster
* @date 2026/7/15
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_EDITOR_GUI_API LUNA_EXPORT
#include "Internal.hpp"
#include <Luna/VG/Shapes.hpp>
#include <cmath>
#include <cstring>

namespace Luna
{
    namespace EditorGUI
    {
        namespace Internal
        {
            struct PopupPanelDrawData
            {
                const c8* prefix = nullptr;
                Float4U background_fallback = Float4U(0.0f);
                bool show_arrow = false;
                RectF arrow_target_rect = RectF(0.0f, 0.0f, 0.0f, 0.0f);
                u32 arrow_side = U32_MAX;
                Float2U arrow[3];
                Float2U inner_arrow[3];
            };

            static const Float2U ARROW_NORMALS[] = {
                Float2U(0.0f, -1.0f), Float2U(1.0f, 0.0f),
                Float2U(0.0f, 1.0f), Float2U(-1.0f, 0.0f)
            };
            static const Float2U ARROW_TANGENTS[] = {
                Float2U(1.0f, 0.0f), Float2U(0.0f, 1.0f),
                Float2U(-1.0f, 0.0f), Float2U(0.0f, -1.0f)
            };

            static f32 dot2(const Float2U& a, const Float2U& b)
            {
                return a.x * b.x + a.y * b.y;
            }

            static f32 panel_radius(GUI::IContext* context, const GUI::ElementHandle& element,
                const RectF& rect)
            {
                return clamp(style_scalar(context, element, "gui.popup.radius", 5.0f),
                    0.0f, min(rect.width, rect.height) * 0.5f);
            }

            static void configure_popover(GUI::IContext* context, const GUI::ElementHandle& popup,
                PopupPanelDrawData& data)
            {
                data.arrow_side = U32_MAX;
                if(!data.show_arrow) return;
                const GUI::Element* element = context->get_element(popup.index);
                const RectF& rect = element->layout_result.rect;
                Float2U screen_origin = context->get_layers()[element->layer].screen_position +
                    Float2U(rect.offset_x, rect.offset_y);
                const RectF& anchor = data.arrow_target_rect;
                if(!std::isfinite(anchor.offset_x) || !std::isfinite(anchor.offset_y) ||
                    !std::isfinite(anchor.width) || !std::isfinite(anchor.height) ||
                    anchor.width < 0.0f || anchor.height < 0.0f || rect.width <= 2.0f || rect.height <= 2.0f)
                {
                    return;
                }
                f32 gaps[] = {
                    screen_origin.y - anchor.offset_y - anchor.height,
                    anchor.offset_x - screen_origin.x - rect.width,
                    anchor.offset_y - screen_origin.y - rect.height,
                    screen_origin.x - anchor.offset_x - anchor.width
                };
                u32 side = 0;
                for(u32 i = 1; i < 4; ++i)
                {
                    if(gaps[i] > gaps[side]) side = i;
                }
                f32 width = style_scalar(context, popup, "gui.popup.arrow_width", 18.0f);
                f32 height = min(style_scalar(context, popup, "gui.popup.arrow_height", 10.0f), gaps[side]);
                f32 radius = panel_radius(context, popup, rect);
                f32 extent = side % 2 == 0 ? rect.width : rect.height;
                if(!std::isfinite(width) || !std::isfinite(height) || width <= 2.0f || height <= 2.0f ||
                    extent < 2.0f * radius + width + 2.0f) return;
                Float2U origins[] = {Float2U(0.0f), Float2U(rect.width, 0.0f),
                    Float2U(rect.width, rect.height), Float2U(0.0f, rect.height)};
                Float2U normal = ARROW_NORMALS[side];
                Float2U tangent = ARROW_TANGENTS[side];
                Float2U target(anchor.offset_x + anchor.width * 0.5f - screen_origin.x,
                    anchor.offset_y + anchor.height * 0.5f - screen_origin.y);
                f32 center = clamp(dot2(target - origins[side], tangent),
                    radius + width * 0.5f + 1.0f, extent - radius - width * 0.5f - 1.0f);
                Float2U base = origins[side] + tangent * center;
                // Extend the base into the body so the inset shapes overlap at the join.
                f32 overlap = min(4.0f, min(rect.width, rect.height) * 0.25f);
                f32 half_width = width * 0.5f * (height + overlap) / height;
                data.arrow[0] = base - tangent * half_width - normal * overlap;
                data.arrow[1] = base + normal * height;
                data.arrow[2] = base + tangent * half_width - normal * overlap;
                Float2U screen_tip = screen_origin + data.arrow[1];
                Float2U screen_size = context->get_frame_desc().logical_size;
                if(screen_tip.x < 1.0f || screen_tip.y < 1.0f ||
                    screen_tip.x > screen_size.x - 1.0f || screen_tip.y > screen_size.y - 1.0f) return;

                f32 slant = sqrt(half_width * half_width + (height + overlap) * (height + overlap));
                f32 inradius = half_width * (height + overlap) / (half_width + slant);
                if(inradius <= 1.0f) return;
                Float2U incenter = base + normal * (inradius - overlap);
                f32 scale = (inradius - 1.0f) / inradius;
                for(u32 i = 0; i < 3; ++i)
                {
                    data.inner_arrow[i] = incenter + (data.arrow[i] - incenter) * scale;
                }
                if(dot2(data.inner_arrow[1] - origins[side], normal) <= -1.0f) return;
                data.arrow_side = side;
                // Descendants keep the original body clip established by apply_layout.
                GUI::LayoutResult result = element->layout_result;
                f32 left = min(0.0f, data.arrow[1].x) - 1.0f;
                f32 top = min(0.0f, data.arrow[1].y) - 1.0f;
                f32 right = max(rect.width, data.arrow[1].x) + 1.0f;
                f32 bottom = max(rect.height, data.arrow[1].y) + 1.0f;
                result.clip_rect = RectF(rect.offset_x + left, rect.offset_y + top, right - left, bottom - top);
                context->set_layout_result(popup, result);
            }

            static RV draw_popover_shape(GUI::IContext* context, const GUI::ElementHandle& element,
                const PopupPanelDrawData& data, f32 inset, Span<const RoundedRectEffect> effects,
                GUI::paint_order_id_t paint_order_id)
            {
                const RectF& rect = context->get_element(element.index)->layout_result.rect;
                Vector<f32> shape_floats;
                GUI::sdf_shape_add_operation(shape_floats, GUI::SDFShapeInstruction::union_op);
                GUI::sdf_shape_add_rounded_rectangle(shape_floats,
                    RectF(inset, inset, rect.width - inset * 2.0f, rect.height - inset * 2.0f),
                    Float4U(max(panel_radius(context, element, rect) - inset, 0.0f)));
                const Float2U* arrow = inset > 0.0f ? data.inner_arrow : data.arrow;
                GUI::sdf_shape_add_triangle(shape_floats, arrow[0], arrow[1], arrow[2]);
                auto shape = context->append_sdf_shape_program(shape_floats.cspan());
                if(failed(shape)) return shape.errcode();
                Vector<f32> color_floats;
                for(const RoundedRectEffect& effect : effects)
                {
                    if(effect.shadow)
                    {
                        GUI::sdf_color_add_shadow(color_floats, effect.color, effect.shadow_desc.offset,
                            effect.shadow_desc.softness, effect.shadow_desc.spread, GUI::SDFClipDesc::inner(0.0f));
                    }
                    else GUI::sdf_color_add_solid(color_floats, effect.color);
                }
                auto color = context->append_sdf_color_program(color_floats.cspan());
                if(failed(color)) return color.errcode();
                GUI::DrawCommand command;
                command.type = GUI::DrawCommandType::sdf;
                command.rect_reference = GUI::DrawCommandRectReference::element;
                command.sdf.shape = shape.get();
                command.sdf.color = color.get();
                context->draw(command, paint_order_id);
                return ok;
            }

            static void set_popover_backdrop_mask(GUI::IContext* context,
                const GUI::ElementHandle& element, const PopupPanelDrawData& data, GUI::DrawCommand& command)
            {
                Ref<FrameState> frame = frame_state(context);
                if(!frame->popup_shape_buffer) frame->popup_shape_buffer = VG::new_shape_buffer();
                Vector<f32>& points = frame->popup_shape_buffer->get_shape_points(true);
                const RectF& rect = context->get_element(element.index)->layout_result.rect;
                f32 radius = max(panel_radius(context, element, rect) - 1.0f, 0.0f);
                Float2U origins[] = {Float2U(1.0f), Float2U(rect.width - 1.0f, 1.0f),
                    Float2U(rect.width - 1.0f, rect.height - 1.0f), Float2U(1.0f, rect.height - 1.0f)};
                u32 begin = (u32)points.size();
                VG::ShapeBuilder::move_to(points, 1.0f + radius, 1.0f);
                for(u32 side = 0; side < 4; ++side)
                {
                    Float2U tangent = ARROW_TANGENTS[side];
                    if(side == data.arrow_side)
                    {
                        Float2U normal = ARROW_NORMALS[side];
                        const Float2U* arrow = data.inner_arrow;
                        f32 tip_distance = dot2(arrow[1] - origins[side], normal);
                        for(u32 vertex : {0u, 2u})
                        {
                            f32 base_distance = dot2(arrow[vertex] - origins[side], normal);
                            f32 amount = -base_distance / (tip_distance - base_distance);
                            Float2U join = arrow[vertex] + (arrow[1] - arrow[vertex]) * amount;
                            VG::ShapeBuilder::line_to(points, join.x, join.y);
                            if(vertex == 0) VG::ShapeBuilder::line_to(points, arrow[1].x, arrow[1].y);
                        }
                    }
                    Float2U end = origins[(side + 1) % 4] - tangent * radius;
                    VG::ShapeBuilder::line_to(points, end.x, end.y);
                    if(radius > 0.0f)
                    {
                        VG::ShapeBuilder::circle_to(points, radius, -90.0f + side * 90.0f, side * 90.0f);
                    }
                }
                f32 left = min(1.0f, data.inner_arrow[1].x);
                f32 top = min(1.0f, data.inner_arrow[1].y);
                f32 right = max(rect.width - 1.0f, data.inner_arrow[1].x);
                f32 bottom = max(rect.height - 1.0f, data.inner_arrow[1].y);
                RectF bounds(left, top, right - left, bottom - top);
                command.rect = bounds;
                command.rect_layout_scale = Float4U(0.0f);
                command.shape.buffer = frame->popup_shape_buffer;
                command.shape.first_command = begin;
                command.shape.num_commands = (u32)points.size() - begin;
                command.shape.bounds = bounds;
            }

            Ref<PopupState> popup_state(GUI::IContext* context, id_t id, bool create)
            {
                id_t state_id = GUI::make_state_id<PopupState>(id);
                if(object_t object = context->get_state(state_id))
                {
                    object_retain(object);
                    Ref<PopupState> result;
                    result.attach(object);
                    return result;
                }
                if(!create) return nullptr;
                Ref<PopupState> result = new_object<PopupState>();
                lupanic_if_failed(context->set_state(state_id, result.object(), GUI::StateLifetime::context));
                return result;
            }

            static R<GUI::paint_order_id_t> draw_panel(GUI::IContext* context,
                const GUI::ElementHandle& element, GUI::DrawPhase,
                GUI::paint_order_id_t paint_order_id, void* userdata)
            {
                PopupPanelDrawData* data = (PopupPanelDrawData*)userdata;
                if(!data || !data->prefix) return E_BAD_ARGUMENTS;
                const c8* prefix = data->prefix;
                String name;
                strprintf(name, "gui.%s.background", prefix);
                Float4U background = style_color(context, element, name.c_str(), data->background_fallback);
                strprintf(name, "gui.%s.border", prefix);
                Float4U border = style_color(context, element, name.c_str(), Float4U(0.24f, 0.30f, 0.38f, 1.0f));
                strprintf(name, "gui.%s.radius", prefix);
                f32 radius = style_scalar(context, element, name.c_str(), 5.0f);
                strprintf(name, "gui.%s.backdrop_softness", prefix);
                bool draw_backdrop = style_scalar(context, element, name.c_str(), 0.0f) > 0.0f;
                f32 shadow_softness = style_scalar(context, element, "gui.shadow.softness", 6.0f);
                RoundedRectEffect outer_effects[2];
                outer_effects[0].shadow = true;
                outer_effects[0].color = style_color(context, element, "gui.shadow.dark",
                    Float4U(0.0f, 0.0f, 0.0f, 0.28f));
                outer_effects[0].color.w = min(outer_effects[0].color.w * 1.18f, 0.46f);
                outer_effects[0].shadow_desc.offset = Float2U(0.0f, shadow_softness * 1.4f);
                outer_effects[0].shadow_desc.softness = shadow_softness * 3.0f;
                outer_effects[1].color = border;
                bool show_arrow = data->arrow_side != U32_MAX;
                RV outer_result = show_arrow ? draw_popover_shape(context, element, *data, 0.0f,
                    Span<const RoundedRectEffect>(outer_effects, 2), paint_order_id) :
                    draw_rounded_rect_effects(context, element, RectF(), Float4U(), radius,
                        Span<const RoundedRectEffect>(outer_effects, 2), paint_order_id);
                if(failed(outer_result))
                {
                    return outer_result.errcode();
                }
                GUI::paint_order_id_t fill_paint_order_id = paint_order_id + 1;
                if(draw_backdrop)
                {
                    GUI::DrawCommand backdrop;
                    backdrop.type = GUI::DrawCommandType::backdrop_blur;
                    backdrop.rect_reference = GUI::DrawCommandRectReference::element;
                    backdrop.rect = RectF(1.0f, 1.0f, -2.0f, -2.0f);
                    backdrop.rect_layout_scale = Float4U(0.0f, 0.0f, 1.0f, 1.0f);
                    backdrop.radius = max(radius - 1.0f, 0.0f);
                    if(show_arrow) set_popover_backdrop_mask(context, element, *data, backdrop);
                    context->draw(backdrop, paint_order_id + 1);
                    fill_paint_order_id = paint_order_id + 2;
                }

                RoundedRectEffect fill;
                fill.color = background;
                RV fill_result = show_arrow ? draw_popover_shape(context, element, *data, 1.0f,
                    Span<const RoundedRectEffect>(&fill, 1), fill_paint_order_id) :
                    draw_rounded_rect_effects(context, element,
                        RectF(1.0f, 1.0f, -2.0f, -2.0f), Float4U(), max(radius - 1.0f, 0.0f),
                        Span<const RoundedRectEffect>(&fill, 1), fill_paint_order_id);
                if(failed(fill_result))
                {
                    return fill_result.errcode();
                }
                return fill_paint_order_id;
            }

            static void set_panel_draw_config(GUI::IContext* context,
                const GUI::ElementHandle& element, const c8* prefix,
                const Float4U& background_fallback)
            {
                PopupPanelDrawData* data = allocate_frame<PopupPanelDrawData>(context);
                data->prefix = prefix;
                data->background_fallback = background_fallback;
                GUI::DrawConfig draw;
                draw.name = Name("gui.popup_panel");
                draw.callback = draw_panel;
                draw.userdata = data;
                context->set_draw_config(element, draw);
                String name;
                strprintf(name, "gui.%s.backdrop_softness", prefix);
                f32 softness = style_scalar(context, element, name.c_str(), 0.0f);
                if(softness > 0.0f)
                {
                    strprintf(name, "gui.%s.backdrop_downsample_level", prefix);
                    f32 downsample_level =
                        style_scalar(context, element, name.c_str(), 1.0f);
                    GUI::BackdropBlurCaptureDesc capture;
                    capture.softness = softness;
                    capture.downsample_level = (u8)clamp(
                        (i32)round(downsample_level), 0, 4);
                    context->set_backdrop_blur_capture(element, capture);
                }
            }

            static GUI::LayoutConfig panel_layout(GUI::IContext* context,
                const GUI::ElementHandle& element, const GUI::LayoutConfig& input, const c8* prefix)
            {
                GUI::LayoutConfig result = input;
                String name;
                strprintf(name, "gui.%s.padding", prefix);
                f32 padding = style_scalar(context, element, name.c_str(), 7.0f);
                result.padding = Float4U(padding);
                return result;
            }
        }

        LUNA_EDITOR_GUI_API void open_popup(GUI::IContext* context, id_t id)
        {
            luassert(context && id);
            Ref<Internal::PopupState> state = Internal::popup_state(context, id, true);
            if(state->open) return;
            state->open = true;
            context->request_redraw();
        }

        LUNA_EDITOR_GUI_API void close_popup(GUI::IContext* context, id_t id)
        {
            luassert(context && id);
            Ref<Internal::PopupState> state = Internal::popup_state(context, id, false);
            if(!state || !state->open) return;
            context->clear_state(GUI::make_state_id<Internal::PopupState>(id));
            if(state->active_submenu) close_popup(context, state->active_submenu);
            context->request_redraw();
        }

        LUNA_EDITOR_GUI_API bool is_popup_open(GUI::IContext* context, id_t id)
        {
            luassert(context && id);
            Ref<Internal::PopupState> state = Internal::popup_state(context, id, false);
            return state && state->open;
        }

        LUNA_EDITOR_GUI_API bool begin_popup(GUI::IContext* context, id_t id, const PopupDesc& desc,
            GUI::ElementHandle* out_handle)
        {
            luassert(context && id);
            if(!is_popup_open(context, id))
            {
                if(out_handle) *out_handle = GUI::ElementHandle();
                return false;
            }
            context->push_layer(id, desc.position);
            context->set_layer_debug_name(id, Name("GUI Popup"));
            GUI::ElementHandle root = Internal::begin_element(context,
                Internal::derived_id(id, "popup.root"), "Popup", desc.layout);
            context->set_layout_config(root, Internal::panel_layout(context, root, desc.layout, "popup"));
            GUI::Interactable interactable;
            interactable.pointer_hit_behavior = GUI::PointerHitBehavior::target;
            set_flags(interactable.flags, GUI::InteractableFlag::hoverable);
            context->set_interactable(root, interactable);
            Internal::set_panel_draw_config(context, root, "popup",
                Float4U(0.08f, 0.10f, 0.13f, 0.96f));
            auto* draw_data = (Internal::PopupPanelDrawData*)context->get_draw_config(root).userdata;
            draw_data->show_arrow = desc.show_arrow;
            draw_data->arrow_target_rect = desc.arrow_target_rect;
            Ref<Internal::FrameState> frame = Internal::frame_state(context);
            Internal::PopupBuildScope scope;
            scope.popup_id = id;
            scope.root = root;
            scope.action = Internal::allocate_frame<Internal::PopupAction>(context);
            scope.action->id = id;
            scope.action->root = root;
            scope.action->flags = desc.flags;
            if(!frame->popup_stack.empty()) scope.action->parent = frame->popup_stack.back().action;
            frame->popup_stack.push_back(scope);
            if(out_handle) *out_handle = root;
            return true;
        }

        LUNA_EDITOR_GUI_API RV end_popup(GUI::IContext* context, const GUI::ElementHandle& popup, const RectF& rect)
        {
            luassert(context);
            Ref<Internal::FrameState> frame = Internal::frame_state(context);
            luassert(!frame->popup_stack.empty() && frame->popup_stack.back().root.id == popup.id);
            Internal::PopupBuildScope scope = frame->popup_stack.back();
            frame->popup_stack.pop_back();
            GUI::FlexLayoutDesc flex;
            flex.axis = GUI::LayoutAxis::y;
            flex.main_axis_gap = Internal::style_scalar(context, popup, "gui.popup.gap", 4.0f);
            Internal::set_flex_layout(context, popup, flex, GUI::LayoutAxis::y);
            context->pop_layer();
            lutry
            {
                luexp(context->apply_layout(popup, rect));
                GUI::DrawConfig draw = context->get_draw_config(popup);
                if(draw.callback == Internal::draw_panel && draw.userdata)
                {
                    auto* draw_data = (Internal::PopupPanelDrawData*)draw.userdata;
                    Internal::configure_popover(context, popup, *draw_data);
                }
                Internal::add_action(context, Internal::ActionType::popup, scope.popup_id, scope.action);
                Ref<Internal::PopupState> state = Internal::popup_state(context, scope.popup_id, false);
                if(state && state->close_after_build) close_popup(context, scope.popup_id);
            }
            lucatchret;
            return ok;
        }

        void Internal::resolve_tooltip_action(GUI::IContext* context, id_t id, TooltipAction& action)
        {
            TooltipState& state = *action.state;
            GUI::InteractionState interaction = context->get_interaction_state(action.owner);
            if(!action.owner || !(interaction.hovered || interaction.subtree_hovered))
            {
                state.hovered_owner = 0;
                if(action.visible) context->request_redraw();
                return;
            }
            const f64 now = context->get_frame_desc().time;
            if(state.hovered_owner != action.owner)
            {
                state.hovered_owner = action.owner;
                state.hover_start_time = now;
            }
            const f64 due = state.hover_start_time + action.delay;
            if(now < due) context->request_redraw(due - now);
            else if(!action.visible) context->request_redraw();
            else context->set_layer_screen_position(id, context->get_pointer_position() + action.offset);
        }

        LUNA_EDITOR_GUI_API bool begin_tooltip(GUI::IContext* context, id_t id,
            const GUI::ElementHandle& owner, const TooltipDesc& desc, GUI::ElementHandle* out_handle)
        {
            luassert(context && id);
            Ref<Internal::TooltipState> state = Internal::widget_state<Internal::TooltipState>(context, id);
            auto* action = Internal::allocate_frame<Internal::TooltipAction>(context);
            action->owner = owner.id;
            action->state = state.get();
            action->delay = max(desc.delay, 0.0f);
            action->offset = desc.offset;
            action->visible = owner.id && state->hovered_owner == owner.id &&
                context->get_frame_desc().time >= state->hover_start_time + action->delay;
            Internal::add_action(context, Internal::ActionType::tooltip, id, action);
            if(!action->visible)
            {
                if(out_handle) *out_handle = GUI::ElementHandle();
                return false;
            }
            Float2U position = context->get_pointer_position() + desc.offset;
            context->push_layer(id, position);
            context->set_layer_debug_name(id, Name("GUI Tooltip"));
            GUI::ElementHandle root = Internal::begin_element(context,
                Internal::derived_id(id, "tooltip.root"), "Tooltip", desc.layout);
            context->set_layout_config(root, Internal::panel_layout(context, root, desc.layout, "tooltip"));
            Internal::set_panel_draw_config(context, root, "tooltip",
                Float4U(0.05f, 0.06f, 0.07f, 0.96f));
            if(out_handle) *out_handle = root;
            return true;
        }

        LUNA_EDITOR_GUI_API RV end_tooltip(GUI::IContext* context, const GUI::ElementHandle& tooltip,
            const RectF& rect)
        {
            luassert(context);
            GUI::FlexLayoutDesc flex;
            flex.axis = GUI::LayoutAxis::y;
            flex.main_axis_gap = Internal::style_scalar(context, tooltip, "gui.tooltip.gap", 4.0f);
            Internal::set_flex_layout(context, tooltip, flex, GUI::LayoutAxis::y);
            context->pop_layer();
            return context->apply_layout(tooltip, rect);
        }

        LUNA_EDITOR_GUI_API GUI::ElementHandle set_item_tooltip(GUI::IContext* context, id_t id,
            const GUI::ElementHandle& owner, const c8* content, const TooltipDesc& desc)
        {
            GUI::ElementHandle root;
            if(!begin_tooltip(context, id, owner, desc, &root)) return root;
            usize length = content ? strlen(content) : 0;
            f32 width = min(max((f32)length * 8.0f + 20.0f, 80.0f), max(desc.max_width, 80.0f));
            usize characters_per_line = max((usize)((width - 14.0f) / 8.0f), (usize)1);
            usize line_count = max((length + characters_per_line - 1) / characters_per_line, (usize)1);
            f32 height = max((f32)line_count * 20.0f + 14.0f, 36.0f);
            GUI::LayoutConfig text_layout;
            text_layout.width.kind = GUI::SizeKind::fixed;
            text_layout.width.value = width - 14.0f;
            text_layout.height.kind = GUI::SizeKind::fixed;
            text_layout.height.value = height - 14.0f;
            text(context, Internal::derived_id(id, "tooltip.text"), content ? content : "", text_layout);
            lupanic_if_failed(end_tooltip(context, root, RectF(0.0f, 0.0f, width, height)));
            return root;
        }
    }
}
