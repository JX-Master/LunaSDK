/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Overlay.hpp
* @author JXMaster
* @date 2026/7/15
*/
#pragma once
#include "Widgets.hpp"

namespace Luna
{
    namespace EditorGUI
    {
        //! Opens a popup. A matching @ref begin_popup observes this request immediately when called later in the frame.
        //! @remark A transition from closed to open requests another update. Opening an open popup has no effect.
        //! @param[in] context The GUI context that owns the popup state.
        //! @param[in] id Stable popup ID.
        LUNA_EDITOR_GUI_API void open_popup(GUI::IContext* context, id_t id);
        //! Closes a popup and clears its persistent open state.
        //! @remark Closing an open popup requests a rebuild to remove its layer and any open submenus.
        //! @param[in] context The GUI context that owns the popup state.
        //! @param[in] id Stable popup ID.
        LUNA_EDITOR_GUI_API void close_popup(GUI::IContext* context, id_t id);
        //! Checks whether a popup is open.
        //! @param[in] context The GUI context that owns the popup state.
        //! @param[in] id Stable popup ID.
        //! @return Returns `true` if @p id currently has open popup state.
        LUNA_EDITOR_GUI_API bool is_popup_open(GUI::IContext* context, id_t id);
        //! Begins an open popup as a new GUI layer.
        //! @param[in] context The GUI context receiving the popup layer.
        //! @param[in] id Stable popup and layer ID previously passed to @ref open_popup.
        //! @param[in] desc Popup position, layout and closing behavior.
        //! @param[out] out_handle Optional destination for the popup root element. Receives an invalid handle when
        //! the popup is closed.
        //! @return Returns `true` when popup content should be submitted. Call @ref end_popup only in this case.
        LUNA_EDITOR_GUI_API bool begin_popup(GUI::IContext* context, id_t id, const PopupDesc& desc,
            GUI::ElementHandle* out_handle = nullptr);
        //! Ends a popup layer and arranges its content vertically inside @p rect.
        //! @param[in] context The GUI context containing the open popup scope.
        //! @param[in] popup The popup root returned by @ref begin_popup.
        //! @param[in] rect Root rectangle in popup-layer coordinates.
        //! @return Returns success or failure code from layout.
        LUNA_EDITOR_GUI_API RV end_popup(GUI::IContext* context, const GUI::ElementHandle& popup, const RectF& rect);

        //! Begins a delayed tooltip layer for an owner element.
        //! @remark Submit every update, including while hidden. The current routing pass starts or cancels the
        //! hover deadline during @ref resolve_interactions.
        //! @param[in] context The GUI context receiving the tooltip layer.
        //! @param[in] id Stable tooltip and layer ID.
        //! @param[in] owner Element whose continuous hover state controls tooltip visibility.
        //! @param[in] desc Tooltip delay, offset and layout behavior.
        //! @param[out] out_handle Optional destination for the tooltip root element. Receives an invalid handle when
        //! the tooltip is not visible.
        //! @return Returns `true` when tooltip content should be submitted. Call @ref end_tooltip only in this case.
        LUNA_EDITOR_GUI_API bool begin_tooltip(GUI::IContext* context, id_t id,
            const GUI::ElementHandle& owner, const TooltipDesc& desc = TooltipDesc(),
            GUI::ElementHandle* out_handle = nullptr);
        //! Ends a tooltip layer and arranges its content vertically inside @p rect.
        //! @param[in] context The GUI context containing the open tooltip layer.
        //! @param[in] tooltip The tooltip root returned by @ref begin_tooltip.
        //! @param[in] rect Root rectangle in tooltip-layer coordinates.
        //! @return Returns success or failure code from layout.
        LUNA_EDITOR_GUI_API RV end_tooltip(GUI::IContext* context, const GUI::ElementHandle& tooltip,
            const RectF& rect);
        //! Adds a delayed single-text tooltip for an owner element.
        //! @param[in] context The GUI context receiving the tooltip when visible.
        //! @param[in] id Stable tooltip and layer ID.
        //! @param[in] owner Element whose continuous hover state controls tooltip visibility.
        //! @param[in] content Null-terminated UTF-8 tooltip text.
        //! @param[in] desc Tooltip delay, offset and sizing behavior.
        //! @return Returns the tooltip root when visible, or an invalid handle otherwise.
        LUNA_EDITOR_GUI_API GUI::ElementHandle set_item_tooltip(GUI::IContext* context, id_t id,
            const GUI::ElementHandle& owner, const c8* content, const TooltipDesc& desc = TooltipDesc());

        //! Adds a combo box backed by an integer item index.
        //! @param[in] context The GUI context receiving the element and popup.
        //! @param[in] id Stable combo ID.
        //! @param[in] label Optional debug label.
        //! @param[in,out] current_item Selected zero-based item index. Non-empty lists clamp this value during submission.
        //! A selection requests a rebuild. The next call for this ID applies the selected index before returning.
        //! The pointer need only remain valid for the duration of this call.
        //! @param[in] items Null-terminated UTF-8 item labels.
        //! @param[in] layout Layout configuration for the combo preview.
        //! @param[in] desc Combo interaction and popup sizing.
        //! @return Returns the created preview element.
        LUNA_EDITOR_GUI_API GUI::ElementHandle combo(GUI::IContext* context, id_t id, const c8* label,
            i32* current_item, Span<const c8*> items,
            const GUI::LayoutConfig& layout = GUI::LayoutConfig(),
            const ComboDesc& desc = ComboDesc());

        //! Begins a horizontally arranged menu bar.
        //! @param[in] context The GUI context receiving the element.
        //! @param[in] id Stable menu-bar ID.
        //! @param[in] label Optional debug label.
        //! @param[in] layout Layout configuration for the bar.
        //! @param[in] desc Top-level item spacing.
        //! @return Returns the created menu-bar element. Call @ref end_menu_bar after submitting its menus.
        LUNA_EDITOR_GUI_API GUI::ElementHandle begin_menu_bar(GUI::IContext* context, id_t id,
            const c8* label = nullptr, const GUI::LayoutConfig& layout = GUI::LayoutConfig(),
            const MenuBarDesc& desc = MenuBarDesc());
        //! Ends a menu bar and installs its deferred horizontal layout.
        //! @param[in] context The GUI context containing the open menu-bar scope.
        //! @param[in] menu_bar The element returned by @ref begin_menu_bar.
        LUNA_EDITOR_GUI_API void end_menu_bar(GUI::IContext* context, const GUI::ElementHandle& menu_bar);
        //! Begins a top-level menu or submenu.
        //! @param[in] context The GUI context receiving the menu item and optional popup.
        //! @param[in] id Stable menu ID.
        //! @param[in] label Null-terminated UTF-8 menu label.
        //! @param[in] desc Menu interaction behavior.
        //! @param[out] out_handle Optional destination for the menu-header element.
        //! @param[in] layout Layout configuration for the menu header.
        //! @return Returns `true` when menu contents should be submitted. Call @ref end_menu only in this case.
        LUNA_EDITOR_GUI_API bool begin_menu(GUI::IContext* context, id_t id, const c8* label,
            const MenuItemDesc& desc = MenuItemDesc(), GUI::ElementHandle* out_handle = nullptr,
            const GUI::LayoutConfig& layout = GUI::LayoutConfig());
        //! Ends the current menu popup.
        //! @param[in] context The GUI context containing the open menu popup.
        //! @param[in] rect Popup root rectangle in menu-layer coordinates.
        //! @return Returns success or failure code from popup layout.
        LUNA_EDITOR_GUI_API RV end_menu(GUI::IContext* context, const RectF& rect);
        //! Begins one menu item as a generic horizontal child container.
        //! @param[in] context The GUI context receiving the element.
        //! @param[in] id Element ID.
        //! @param[in] label Debug label. This value is not rendered automatically.
        //! @param[in] desc Menu-item behavior and appearance.
        //! @param[in] layout Layout configuration.
        //! @return Returns the created menu-item element. Call @ref end_menu_item after submitting its children.
        //! @remark Icons, text, shortcut labels and other content are ordinary children. The menu item does not
        //! inspect or special-case child element types.
        LUNA_EDITOR_GUI_API GUI::ElementHandle begin_menu_item(GUI::IContext* context, id_t id,
            const c8* label = nullptr, const MenuItemDesc& desc = MenuItemDesc(),
            const GUI::LayoutConfig& layout = GUI::LayoutConfig());
        //! Ends a menu-item child container begun by @ref begin_menu_item.
        //! @param[in] context The GUI context containing the open menu-item scope.
        LUNA_EDITOR_GUI_API void end_menu_item(GUI::IContext* context);
        //! Adds one menu item.
        //! @param[in] context The GUI context receiving the item.
        //! @param[in] id Stable item ID.
        //! @param[in] label Null-terminated UTF-8 item label.
        //! @param[in] selected Whether to render the item as selected.
        //! @param[in] desc Item interaction, shortcut and disabled-state behavior.
        //! @param[in] layout Layout configuration for the item.
        //! @return Returns the created item element. Query the returned handle for click state.
        LUNA_EDITOR_GUI_API GUI::ElementHandle menu_item(GUI::IContext* context, id_t id, const c8* label,
            bool selected = false, const MenuItemDesc& desc = MenuItemDesc(),
            const GUI::LayoutConfig& layout = GUI::LayoutConfig());
        //! Adds one checkable menu item.
        //! @param[in] context The GUI context receiving the item.
        //! @param[in] id Stable item ID.
        //! @param[in] label Null-terminated UTF-8 item label.
        //! @param[in,out] selected Optional checked value toggled during @ref resolve_interactions.
        //! Keep the value alive until interaction resolution completes.
        //! @param[in] desc Item interaction, shortcut and disabled-state behavior.
        //! @param[in] layout Layout configuration for the item.
        //! @return Returns the created item element.
        LUNA_EDITOR_GUI_API GUI::ElementHandle menu_item(GUI::IContext* context, id_t id, const c8* label,
            bool* selected, const MenuItemDesc& desc = MenuItemDesc(),
            const GUI::LayoutConfig& layout = GUI::LayoutConfig());
        //! Adds a separator to the current menu.
        //! @param[in] context The GUI context receiving the separator.
        //! @param[in] id Stable separator ID.
        //! @param[in] layout Layout configuration for the separator.
        //! @return Returns the created separator element.
        LUNA_EDITOR_GUI_API GUI::ElementHandle menu_separator(GUI::IContext* context, id_t id,
            const GUI::LayoutConfig& layout = GUI::LayoutConfig());
    }
}
