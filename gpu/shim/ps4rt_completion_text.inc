// SPDX-License-Identifier: GPL-2.0-or-later
// Included by ps4rt_trophy_ui.inc within the overlay's private namespace.
// Only bold text: the decorative completion medal belongs to the launcher.
void TrophyCompletionText() {
    constexpr auto label="GOOD JOB!";
    constexpr ImU32 color=IM_COL32(255,243,175,255);
    const bool native_bold=completion_bold_font!=nullptr;
    ImGui::PushFont(native_bold?completion_bold_font:ImGui::GetFont(),28.f);
    const float available=ImGui::GetContentRegionAvail().x;
    const auto size=ImGui::CalcTextSize(label);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX()+std::max(0.f,available-size.x-12.f*base_scale));
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(color),"%s",label);
    if(!native_bold) {
        // A deliberate extra sub-pixel glyph pass preserves bold emphasis
        // when neither local Windows bold font is installed (e.g. Wine).
        const auto pos=ImGui::GetItemRectMin();
        ImGui::GetWindowDrawList()->AddText({pos.x+.65f*base_scale,pos.y},color,label);
    }
    ImGui::PopFont();
}
