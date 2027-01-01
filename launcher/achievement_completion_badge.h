// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Original vector completion badge. No image, platform asset or download.
namespace So5CompletionBadge {
constexpr Gdiplus::REAL Width=252.f,Height=64.f;
inline void RoundedPath(Gdiplus::GraphicsPath& path,Gdiplus::RectF r,Gdiplus::REAL corner) {
    const auto d=corner*2;
    path.AddArc(r.X,r.Y,d,d,180,90);
    path.AddArc(r.GetRight()-d,r.Y,d,d,270,90);
    path.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0,90);
    path.AddArc(r.X,r.GetBottom()-d,d,d,90,90);
    path.CloseFigure();
}
inline void Draw(Gdiplus::Graphics& g,const Gdiplus::RectF& destination) {
    using namespace Gdiplus;
    if(destination.Width<=0 || destination.Height<=0 || !g.IsVisible(destination))return;
    const auto state=g.Save();
    g.TranslateTransform(destination.X,destination.Y);
    g.ScaleTransform(destination.Width/Width,destination.Height/Height);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    // Outer halo, a fine metallic rim, dark teal glass and a second hairline.
    GraphicsPath outline;RoundedPath(outline,RectF(2,2,248,60),12);
    Pen glow(Color(55,255,194,88),4.f);g.DrawPath(&glow,&outline);
    LinearGradientBrush body(RectF(2,2,248,60),Color(255,13,28,44),Color(255,19,64,69),LinearGradientModeForwardDiagonal);
    g.FillPath(&body,&outline);
    Pen rim(Color(255,223,174,86),1.25f);g.DrawPath(&rim,&outline);
    GraphicsPath inner;RoundedPath(inner,RectF(5.5f,5.5f,241,53),9);
    Pen hairline(Color(100,105,205,202),.7f);g.DrawPath(&hairline,&inner);
    // The medal is a custom eight-point compass motif with an inner gilded star.
    LinearGradientBrush medal(RectF(12,9,47,47),Color(255,38,109,114),Color(255,7,30,43),LinearGradientModeVertical);
    g.FillEllipse(&medal,12,9,47,47);
    Pen gold(Color(255,248,208,112),1.7f);g.DrawEllipse(&gold,RectF(12.5f,9.5f,46,46));
    Pen dim_gold(Color(170,187,154,84),.8f);g.DrawEllipse(&dim_gold,16,13,39,39);
    const PointF compass[]={{35.5f,13.5f},{39.5f,25.5f},{47.5f,20.5f},{43,28.5f},{54.5f,32.5f},{43,36.5f},
        {47.5f,44.5f},{39.5f,39.5f},{35.5f,51.5f},{31.5f,39.5f},{23.5f,44.5f},{28,36.5f},
        {16.5f,32.5f},{28,28.5f},{23.5f,20.5f},{31.5f,25.5f}};
    SolidBrush muted_gold(Color(255,188,142,65));g.FillPolygon(&muted_gold,compass,16);
    const PointF star[]={{35.5f,17.5f},{39.2f,28.8f},{50.5f,32.5f},{39.2f,36.2f},
        {35.5f,47.5f},{31.8f,36.2f},{20.5f,32.5f},{31.8f,28.8f}};
    LinearGradientBrush gleam(RectF(20,17,31,31),Color(255,255,248,192),Color(255,226,164,50),LinearGradientModeVertical);
    g.FillPolygon(&gleam,star,8);
    SolidBrush white_gold(Color(255,255,243,175));g.FillEllipse(&white_gold,33,30,5,5);
    // Gold letterforms and a universal completion count. No translated wording
    // needs fitting and no platform trophy logo is imitated.
    Pen divider(Color(135,221,174,86),.85f);g.DrawLine(&divider,65.f,14.f,65.f,50.f);
    Font title(L"Segoe UI",22.f,FontStyleBold,UnitPixel),count(L"Segoe UI",13.f,FontStyleBold,UnitPixel);
    SolidBrush title_ink(Color(255,255,222,145)),count_ink(Color(255,145,232,230));
    StringFormat format;format.SetAlignment(StringAlignmentNear);format.SetLineAlignment(StringAlignmentCenter);
    format.SetFormatFlags(StringFormatFlagsNoWrap);
    g.DrawString(L"GOOD JOB!",-1,&title,RectF(76,6,155,30),&format,&title_ink);
    g.DrawString(L"41 / 41",-1,&count,RectF(76,37,96,19),&format,&count_ink);
    Pen count_line(Color(160,105,213,209),1.2f);g.DrawLine(&count_line,137,47,217,47);
    const PointF chip[]={{226,11},{228.6f,19.5f},{237,22},{228.6f,24.5f},{226,33},{223.4f,24.5f},{215,22},{223.4f,19.5f}};
    g.FillPolygon(&white_gold,chip,8);
    SolidBrush teal(Color(255,126,217,215));g.FillEllipse(&teal,237,33,3,3);g.FillEllipse(&teal,218,37,4,4);
    g.Restore(state);
}
} // namespace So5CompletionBadge
