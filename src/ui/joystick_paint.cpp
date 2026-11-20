#include "rx_panel.h"
#include <algorithm>
#include <cmath>
namespace {
const double kPi = 3.14159265358979323846;
int ClampNorm(int value) {
    if (value < 0) {
        return 0;
    }
    if (value > 1000) {
        return 1000;
    }
    return value;
}

int AxisToPixel(int norm, int start, int span) {
    if (span <= 1) {
        return start;
    }
    return start + (ClampNorm(norm) * (span - 1) / 1000);
}

const wchar_t* ButtonRoleLabel(size_t one_based) {
    switch (one_based) {
    case 1: return L"X";
    case 2: return L"A";
    case 3: return L"B";
    case 4: return L"Y";
    case 5: return L"L1";
    case 6: return L"R1";
    case 7: return L"L2";
    case 8: return L"R2";
    case 9: return L"SEL";
    case 10: return L"STA";
    case 11: return L"L3";
    case 12: return L"R3";
    default: return L"";
    }
}

}

bool CRxPanel::CalcGamepadPanelRects(const CRect& area, CRect* out_panel, CRect* out_draw_area) const {
    if (!out_panel || !out_draw_area) {
        return false;
    }

    CRect frame = area;
    frame.DeflateRect(2, 2);
    if (frame.Width() < 120 || frame.Height() < 60) {
        return false;
    }

    CRect content = frame;
    content.DeflateRect(10, 8);
    if (content.Width() < 100 || content.Height() < 40) {
        return false;
    }

    const int panel_gap = 12;
    int center_x = content.left + content.Width() / 2;
    CRect left_panel(content.left, content.top, center_x - panel_gap / 2, content.bottom);
    CRect image_panel(center_x + (panel_gap - panel_gap / 2), content.top, content.right, content.bottom);
    bool show_gamepad_panel = (left_panel.Width() >= 120 && image_panel.Width() >= 120 && content.Width() >= 260);
    if (!show_gamepad_panel) {
        return false;
    }

    CRect panel = image_panel;
    panel.DeflateRect(2, 2);
    if (panel.Width() <= 80 || panel.Height() <= 60) {
        return false;
    }

    CRect panel_title(panel.left + 8, panel.top + 2, panel.right - 8, panel.top + 22);
    CRect draw_area = panel;
    draw_area.DeflateRect(8, 8);
    draw_area.top = panel_title.bottom + 20;
    if (draw_area.Width() <= 120 || draw_area.Height() <= 80) {
        return false;
    }

    *out_panel = panel;
    *out_draw_area = draw_area;
    return true;
}

void CRxPanel::DrawJoystickVisualizer(CDC* dc, const CRect& area, const HidJoystickVisualState& state) {
    if (!dc || area.Width() <= 0 || area.Height() <= 0) {
        return;
    }

    CRect frame = area;
    frame.DeflateRect(2, 2);
    if (frame.Width() < 120 || frame.Height() < 60) {
        return;
    }

    dc->FillSolidRect(frame, RGB(241, 245, 249));
    dc->DrawEdge(frame, EDGE_ETCHED, BF_RECT);

    CRect content = frame;
    content.DeflateRect(10, 8);
    if (content.Width() < 100 || content.Height() < 40) {
        return;
    }

    const int panel_gap = 12;
    int center_x = content.left + content.Width() / 2;
    CRect left_panel(content.left, content.top, center_x - panel_gap / 2, content.bottom);
    CRect image_panel(center_x + (panel_gap - panel_gap / 2), content.top, content.right, content.bottom);
    bool show_gamepad_panel = (left_panel.Width() >= 120 && image_panel.Width() >= 120 && content.Width() >= 260);
    if (!show_gamepad_panel) {
        left_panel = content;
        image_panel.SetRectEmpty();
    }

    dc->SetBkMode(TRANSPARENT);
    dc->SelectObject(&m_uiFont);
    dc->SetTextColor(RGB(30, 41, 59));

    left_panel.DeflateRect(2, 2);
    if (left_panel.Width() < 120 || left_panel.Height() < 60) {
        return;
    }
    dc->FillSolidRect(left_panel, RGB(248, 250, 252));
    dc->DrawEdge(left_panel, EDGE_ETCHED, BF_RECT);

    CRect left_panel_title(left_panel.left + 8, left_panel.top + 2, left_panel.right - 8, left_panel.top + 22);
    dc->DrawText(L"Joystick Visualizer", &left_panel_title, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    CRect left_content = left_panel;
    left_content.DeflateRect(8, 8);
    left_content.top = left_panel_title.bottom + 2;
    if (left_content.Width() < 100 || left_content.Height() < 40) {
        return;
    }
    content = left_content;

    const int section_count = 4;
    const int section_gap = 10;
    const int title_band = 22;
    const int plot_padding = 4;

    CRect sections[section_count];
    int usable_width = content.Width() - section_gap * (section_count - 1);
    if (usable_width < section_count * 40) {
        return;
    }
    int base = usable_width / section_count;
    int extra = usable_width % section_count;
    int x = content.left;
    for (int i = 0; i < section_count; ++i) {
        int w = base + (i < extra ? 1 : 0);
        sections[i] = CRect(x, content.top, x + w, content.bottom);
        x += w + section_gap;
    }

    auto draw_title = [&](const CRect& section, const std::wstring& text) {
        CRect title_rect(section.left, section.top, section.right, section.top + title_band);
        dc->DrawText(text.c_str(), &title_rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    };

    auto plot_rect = [&](const CRect& section) {
        CRect r(section.left + plot_padding, section.top + title_band, section.right - plot_padding, section.bottom - plot_padding);
        if (r.Height() < 10) {
            r.bottom = r.top + 10;
        }
        return r;
    };

    {
        CRect section = sections[0];
        std::wstring title = L"X / Y (" + std::to_wstring(state.x_raw) + L", " + std::to_wstring(state.y_raw) + L")";
        draw_title(section, title);

        CRect plot = plot_rect(section);
        int side = (plot.Width() < plot.Height()) ? plot.Width() : plot.Height();
        if (side >= 20) {
            CRect xy(plot.left + (plot.Width() - side) / 2, plot.top + (plot.Height() - side) / 2,
                     plot.left + (plot.Width() - side) / 2 + side, plot.top + (plot.Height() - side) / 2 + side);
            dc->Rectangle(xy);
            dc->MoveTo(xy.left + xy.Width() / 2, xy.top);
            dc->LineTo(xy.left + xy.Width() / 2, xy.bottom);
            dc->MoveTo(xy.left, xy.top + xy.Height() / 2);
            dc->LineTo(xy.right, xy.top + xy.Height() / 2);

            if (state.x_present && state.y_present) {
                int px = AxisToPixel(state.x_norm, xy.left, xy.Width());
                int py = AxisToPixel(state.y_norm, xy.top, xy.Height());
                CBrush knob(RGB(56, 189, 248));
                CBrush* old_brush = dc->SelectObject(&knob);
                dc->Ellipse(px - 8, py - 8, px + 9, py + 9);
                dc->SelectObject(old_brush);
            }
        }
    }

    {
        CRect section = sections[1];
        draw_title(section, L"Z / Rz");

        CRect plot = plot_rect(section);
        int bar_gap = 18;  // previous 8 + requested extra spacing (about +10 px)
        int bar_w = 20;
        int required = bar_w * 2 + bar_gap;
        if (required > plot.Width()) {
            bar_w = (plot.Width() - bar_gap) / 2;
            if (bar_w < 10) {
                bar_w = 10;
                bar_gap = 4;
            }
            required = bar_w * 2 + bar_gap;
        }
        if (bar_w >= 10 && required <= plot.Width()) {
            const int label_h = 14;
            const int label_gap = 2;
            int bar_top = plot.top + label_h + label_gap;
            if (bar_top > plot.bottom - 12) {
                bar_top = plot.top;
            }
            int bar_bottom = plot.bottom - 8;
            if (bar_bottom <= bar_top + 12) {
                bar_bottom = plot.bottom;
            }

            int left = plot.left + (plot.Width() - required) / 2;
            CRect zbar(left, bar_top, left + bar_w, bar_bottom);
            CRect rzbar(zbar.right + bar_gap, bar_top, zbar.right + bar_gap + bar_w, bar_bottom);

            const int label_w = 56;
            CRect zlabel((zbar.left + zbar.right) / 2 - label_w / 2, plot.top, (zbar.left + zbar.right) / 2 + label_w / 2, bar_top);
            CRect rzlabel((rzbar.left + rzbar.right) / 2 - label_w / 2, plot.top, (rzbar.left + rzbar.right) / 2 + label_w / 2, bar_top);

            std::wstring z_text = state.z_present ? std::to_wstring(state.z_raw) : L"-";
            std::wstring rz_text = state.rz_present ? std::to_wstring(state.rz_raw) : L"-";
            dc->SetTextColor(RGB(15, 23, 42));
            dc->DrawText(z_text.c_str(), &zlabel, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            dc->DrawText(rz_text.c_str(), &rzlabel, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

            auto draw_bar = [&](const CRect& bar, bool present, int norm) {
                dc->Rectangle(bar);
                if (present) {
                    int fill_h = ClampNorm(norm) * (bar.Height() - 2) / 1000;
                    CRect fill(bar.left + 1, bar.bottom - 1 - fill_h, bar.right - 1, bar.bottom - 1);
                    dc->FillSolidRect(fill, RGB(34, 197, 94));
                }
            };

            draw_bar(zbar, state.z_present, state.z_norm);
            draw_bar(rzbar, state.rz_present, state.rz_norm);
        }
    }

    {
        CRect section = sections[2];
        std::wstring pov = L"POV(LRUD):" + PovText(state);
        if (state.pov_present && !state.pov_centered && state.pov_degrees >= 0) {
            pov += L" (" + std::to_wstring(state.pov_degrees) + L" deg)";
        }
        draw_title(section, pov);

        CRect plot = plot_rect(section);
        int side = (plot.Width() < plot.Height()) ? plot.Width() : plot.Height();
        if (side >= 20) {
            CRect circle(plot.left + (plot.Width() - side) / 2, plot.top + (plot.Height() - side) / 2,
                         plot.left + (plot.Width() - side) / 2 + side, plot.top + (plot.Height() - side) / 2 + side);
            dc->Ellipse(circle);
            CPoint center((circle.left + circle.right) / 2, (circle.top + circle.bottom) / 2);
            dc->MoveTo(center.x, circle.top + 4);
            dc->LineTo(center.x, circle.bottom - 4);
            dc->MoveTo(circle.left + 4, center.y);
            dc->LineTo(circle.right - 4, center.y);

            if (state.pov_present && !state.pov_centered && state.pov_degrees >= 0) {
                const double rad = (static_cast<double>(state.pov_degrees) - 90.0) * (kPi / 180.0);
                int radius = circle.Width() / 2 - 6;
                if (radius < 4) {
                    radius = 4;
                }
                const int x2 = center.x + static_cast<int>(std::cos(rad) * radius);
                const int y2 = center.y + static_cast<int>(std::sin(rad) * radius);
                CPen pen(PS_SOLID, 3, RGB(249, 115, 22));
                CPen* old_pen = dc->SelectObject(&pen);
                dc->MoveTo(center.x, center.y);
                dc->LineTo(x2, y2);
                dc->SelectObject(old_pen);
                CBrush tip_brush(RGB(249, 115, 22));
                CBrush* old_tip_brush = dc->SelectObject(&tip_brush);
                dc->Ellipse(x2 - 5, y2 - 5, x2 + 6, y2 + 6);
                dc->SelectObject(old_tip_brush);
            } else {
                CBrush center_dot(RGB(148, 163, 184));
                CBrush* old_brush = dc->SelectObject(&center_dot);
                dc->Ellipse(center.x - 3, center.y - 3, center.x + 4, center.y + 4);
                dc->SelectObject(old_brush);
            }
        }
    }

    {
        CRect section = sections[3];
        size_t button_count = state.buttons.size();
        if (button_count == 0) {
            draw_title(section, L"Buttons (none)");
            CRect plot = plot_rect(section);
            dc->DrawText(L"No Button usage in descriptor",
                         &plot,
                         DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        } else {
            draw_title(section, L"Buttons 1-" + std::to_wstring(button_count));

            CRect plot = plot_rect(section);
            int cols = 4;
            int rows = static_cast<int>((button_count + cols - 1) / cols);
            if (button_count <= 8) {
                cols = 4;
                rows = static_cast<int>((button_count + cols - 1) / cols);
            } else if (button_count > 16) {
                cols = 6;
                rows = static_cast<int>((button_count + cols - 1) / cols);
                if (rows > 4) {
                    cols = 8;
                    rows = static_cast<int>((button_count + cols - 1) / cols);
                }
            }
            int spacing_x = 8;
            int spacing_y = 8;
            const int role_gap = 2;
            const int role_h = 12;
            int diameter_w = (plot.Width() - spacing_x * (cols - 1)) / cols;
            int diameter_h = (plot.Height() - spacing_y * (rows - 1) - rows * (role_h + role_gap)) / rows;
            int diameter = (diameter_w < diameter_h) ? diameter_w : diameter_h;
            if (diameter < 10) {
                diameter = 10;
            }
            if (diameter > 36) {
                diameter = 36;
            }

            int grid_w = cols * diameter + (cols - 1) * spacing_x;
            int cell_h = diameter + role_gap + role_h;
            int grid_h = rows * cell_h + (rows - 1) * spacing_y;
            int grid_left = plot.left + ((plot.Width() > grid_w) ? ((plot.Width() - grid_w) / 2) : 0);
            int grid_top = plot.top + ((plot.Height() > grid_h) ? ((plot.Height() - grid_h) / 2) : 0);

            for (size_t i = 0; i < button_count; ++i) {
                int row = static_cast<int>(i / static_cast<size_t>(cols));
                int col = static_cast<int>(i % cols);
                int cell_x = grid_left + col * (diameter + spacing_x);
                int y = grid_top + row * (cell_h + spacing_y);
                CRect btn(cell_x, y, cell_x + diameter, y + diameter);
                if (btn.right > plot.right || btn.bottom > plot.bottom) {
                    continue;
                }

                bool known = i < state.buttons_known.size() && state.buttons_known[i] != 0;
                bool pressed_btn = known && state.buttons[i] != 0;
                COLORREF color = !known ? RGB(148, 163, 184) : (pressed_btn ? RGB(56, 189, 248) : RGB(226, 232, 240));
                CBrush brush(color);
                CBrush* old_brush = dc->SelectObject(&brush);
                dc->Ellipse(btn);
                dc->SelectObject(old_brush);

                wchar_t num[8] = {};
                swprintf_s(num, L"%u%s", static_cast<unsigned int>(i + 1), known ? L"" : L"?");
                dc->DrawText(num, &btn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

                const wchar_t* role = ButtonRoleLabel(i + 1);
                if (role && role[0] != 0) {
                    CRect role_rect(btn.left - 8, btn.bottom + role_gap, btn.right + 8, btn.bottom + role_gap + role_h);
                    dc->SetTextColor(RGB(71, 85, 105));
                    dc->DrawText(role, &role_rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                }
            }
        }
    }

    if (show_gamepad_panel) {
        CRect panel;
        CRect draw_area;
        if (CalcGamepadPanelRects(area, &panel, &draw_area)) {
            dc->FillSolidRect(panel, RGB(248, 250, 252));
            dc->DrawEdge(panel, EDGE_ETCHED, BF_RECT);

            CRect panel_title(panel.left + 8, panel.top + 2, panel.right - 8, panel.top + 22);
            dc->SelectObject(&m_uiFont);
            dc->SetTextColor(RGB(30, 41, 59));
            dc->DrawText(L"Gamepad Mapping", &panel_title, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            auto map_pt = [&](double nx, double ny) {
                return CPoint(draw_area.left + static_cast<int>(nx * static_cast<double>(draw_area.Width())),
                              draw_area.top + static_cast<int>(ny * static_cast<double>(draw_area.Height())));
            };
            auto btn_on = [&](size_t one_based) {
                if (one_based == 0 || one_based > state.buttons.size()) {
                    return false;
                }
                return one_based <= state.buttons_known.size() && state.buttons_known[one_based - 1] && state.buttons[one_based - 1] != 0;
            };

            bool dpad_up = false;
            bool dpad_down = false;
            bool dpad_left = false;
            bool dpad_right = false;
            bool l3_axis_x_present = state.x_present;
            bool l3_axis_y_present = state.y_present;
            int l3_axis_x_norm = state.x_norm;
            int l3_axis_y_norm = state.y_norm;

            if (m_swapDpadL3Enabled) {
                const int x_norm = state.x_present ? ClampNorm(state.x_norm) : 500;
                const int y_norm = state.y_present ? ClampNorm(state.y_norm) : 500;
                const int threshold = 140;
                dpad_left = (x_norm <= (500 - threshold));
                dpad_right = (x_norm >= (500 + threshold));
                dpad_up = (y_norm <= (500 - threshold));
                dpad_down = (y_norm >= (500 + threshold));

                l3_axis_x_present = state.pov_present;
                l3_axis_y_present = state.pov_present;
                l3_axis_x_norm = 500;
                l3_axis_y_norm = 500;
                if (state.pov_present && !state.pov_centered && state.pov_degrees >= 0) {
                    const double rad = (static_cast<double>(state.pov_degrees) - 90.0) * (kPi / 180.0);
                    l3_axis_x_norm = ClampNorm(static_cast<int>(500.0 + std::cos(rad) * 500.0));
                    l3_axis_y_norm = ClampNorm(static_cast<int>(500.0 + std::sin(rad) * 500.0));
                }
            } else if (state.pov_present && !state.pov_centered && state.pov_degrees >= 0) {
                int sector = ((state.pov_degrees + 22) % 360) / 45;
                switch (sector) {
                case 0:
                    dpad_up = true;
                    break;
                case 1:
                    dpad_up = true;
                    dpad_right = true;
                    break;
                case 2:
                    dpad_right = true;
                    break;
                case 3:
                    dpad_down = true;
                    dpad_right = true;
                    break;
                case 4:
                    dpad_down = true;
                    break;
                case 5:
                    dpad_down = true;
                    dpad_left = true;
                    break;
                case 6:
                    dpad_left = true;
                    break;
                case 7:
                    dpad_up = true;
                    dpad_left = true;
                    break;
                default:
                    break;
                }
            }

            const int short_side = (draw_area.Width() < draw_area.Height()) ? draw_area.Width() : draw_area.Height();
            const int marker_r = (short_side >= 260) ? 14 : 12;
            const int stick_outer_r = (short_side >= 260) ? 30 : 26;
            const int stick_move_r = (short_side >= 260) ? 18 : 15;
            const int stick_knob_r = (short_side >= 260) ? 10 : 9;

            auto draw_round_marker = [&](double nx, double ny, int radius, bool active, const wchar_t* label) {
                CPoint p = map_pt(nx, ny);
                COLORREF fill = active ? RGB(56, 189, 248) : RGB(226, 232, 240);
                COLORREF border = active ? RGB(14, 116, 144) : RGB(100, 116, 139);
                CPen pen(PS_SOLID, active ? 2 : 1, border);
                CBrush brush(fill);
                CPen* old_pen = dc->SelectObject(&pen);
                CBrush* old_brush = dc->SelectObject(&brush);
                dc->Ellipse(p.x - radius, p.y - radius, p.x + radius + 1, p.y + radius + 1);
                dc->SelectObject(old_brush);
                dc->SelectObject(old_pen);
                if (label && label[0] != 0) {
                    CRect label_rect(p.x - radius - 2, p.y - radius - 2, p.x + radius + 2, p.y + radius + 2);
                    dc->SetTextColor(active ? RGB(255, 255, 255) : RGB(30, 41, 59));
                    dc->DrawText(label, &label_rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                }
            };

            static CFont s_hint_font;
            static bool s_hint_font_ready = false;
            if (!s_hint_font_ready) {
                const int hint_h = -MulDiv(6, dc->GetDeviceCaps(LOGPIXELSY), 72);
                s_hint_font.CreateFontW(hint_h, 0, 0, 0, FW_NORMAL, FALSE, FALSE, 0, DEFAULT_CHARSET,
                                        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                        DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
                s_hint_font_ready = true;
            }

            auto draw_button_id_hint = [&](int anchor_x, int anchor_y, const wchar_t* text) {
                if (!text || text[0] == 0) {
                    return;
                }
                const int hint_w = 24;
                const int hint_h = 10;
                int x = anchor_x;
                int y = anchor_y;
                if (x + hint_w > draw_area.right - 2) {
                    x = draw_area.right - 2 - hint_w;
                }
                if (y + hint_h > draw_area.bottom - 2) {
                    y = draw_area.bottom - 2 - hint_h;
                }
                if (x < draw_area.left + 2) {
                    x = draw_area.left + 2;
                }
                if (y < draw_area.top + 2) {
                    y = draw_area.top + 2;
                }
                CRect r(x, y, x + hint_w, y + hint_h);
                CFont* old_font = dc->SelectObject(&s_hint_font);
                dc->SetTextColor(RGB(71, 85, 105));
                dc->DrawText(text, &r, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
                dc->SelectObject(old_font);
            };

            auto draw_button_id_hint_near = [&](const CRect& target, const wchar_t* text, int y_adjust) {
                draw_button_id_hint(target.right + 2, target.bottom - 7 + y_adjust, text);
            };

            auto draw_rect_marker = [&](double nx, double ny, int w, int h, bool active, const wchar_t* label) {
                CPoint p = map_pt(nx, ny);
                CRect r(p.x - w / 2, p.y - h / 2, p.x + w / 2, p.y + h / 2);
                COLORREF fill = active ? RGB(56, 189, 248) : RGB(226, 232, 240);
                COLORREF border = active ? RGB(14, 116, 144) : RGB(100, 116, 139);
                CPen pen(PS_SOLID, active ? 2 : 1, border);
                CBrush brush(fill);
                CPen* old_pen = dc->SelectObject(&pen);
                CBrush* old_brush = dc->SelectObject(&brush);
                dc->RoundRect(r, CPoint(6, 6));
                dc->SelectObject(old_brush);
                dc->SelectObject(old_pen);
                if (label && label[0] != 0) {
                    dc->SetTextColor(active ? RGB(255, 255, 255) : RGB(30, 41, 59));
                    dc->DrawText(label, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                }
                return r;
            };

            auto draw_stick = [&](double cxn, double cyn, bool axis_x_present, int axis_x_norm,
                                  bool axis_y_present, int axis_y_norm, bool click_pressed, const wchar_t* label) {
                CPoint c = map_pt(cxn, cyn);
                CPen ring_pen(PS_SOLID, click_pressed ? 3 : 2, click_pressed ? RGB(249, 115, 22) : RGB(71, 85, 105));
                CBrush ring_brush(RGB(239, 239, 239));
                CPen* old_pen = dc->SelectObject(&ring_pen);
                CBrush* old_brush = dc->SelectObject(&ring_brush);
                dc->Ellipse(c.x - stick_outer_r, c.y - stick_outer_r, c.x + stick_outer_r + 1, c.y + stick_outer_r + 1);
                dc->SelectObject(old_brush);
                dc->SelectObject(old_pen);

                double dx = 0.0;
                double dy = 0.0;
                if (axis_x_present) {
                    dx = (static_cast<double>(ClampNorm(axis_x_norm)) - 500.0) / 500.0;
                }
                if (axis_y_present) {
                    dy = (static_cast<double>(ClampNorm(axis_y_norm)) - 500.0) / 500.0;
                }
                int px = c.x + static_cast<int>(dx * static_cast<double>(stick_move_r));
                int py = c.y + static_cast<int>(dy * static_cast<double>(stick_move_r));

                if (axis_x_present && axis_y_present) {
                    CBrush knob(click_pressed ? RGB(249, 115, 22) : RGB(56, 189, 248));
                    CBrush* old_knob = dc->SelectObject(&knob);
                    dc->Ellipse(px - stick_knob_r, py - stick_knob_r, px + stick_knob_r + 1, py + stick_knob_r + 1);
                    dc->SelectObject(old_knob);
                } else {
                    CRect unknown(c.x - 10, c.y - 10, c.x + 10, c.y + 10);
                    dc->SetTextColor(RGB(100, 116, 139));
                    dc->DrawText(L"?", &unknown, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                }

                if (label && label[0] != 0) {
                    CRect lr(c.x - 16, c.y + stick_outer_r + 3, c.x + 16, c.y + stick_outer_r + 19);
                    dc->SetTextColor(RGB(71, 85, 105));
                    dc->DrawText(label, &lr, DT_CENTER | DT_TOP | DT_SINGLELINE);
                }
                CRect stick_bounds(c.x - stick_outer_r, c.y - stick_outer_r, c.x + stick_outer_r + 1, c.y + stick_outer_r + 1);
                return stick_bounds;
            };

            CRect outline = draw_area;
            outline.DeflateRect(4, 2);
            CPen outline_pen(PS_SOLID, 1, RGB(203, 213, 225));
            CBrush outline_brush(RGB(248, 250, 252));
            CPen* old_outline_pen = dc->SelectObject(&outline_pen);
            CBrush* old_outline_brush = dc->SelectObject(&outline_brush);
            dc->RoundRect(outline, CPoint(18, 18));
            dc->SelectObject(old_outline_brush);
            dc->SelectObject(old_outline_pen);

            CRect l1_rect = draw_rect_marker(0.30, 0.17, 42, 16, btn_on(5), L"L1");
            CRect r1_rect = draw_rect_marker(0.70, 0.17, 42, 16, btn_on(6), L"R1");
            CRect l2_rect = draw_rect_marker(0.30, 0.24, 42, 16, btn_on(7), L"L2");
            CRect r2_rect = draw_rect_marker(0.70, 0.24, 42, 16, btn_on(8), L"R2");
            draw_button_id_hint_near(l1_rect, L"B5", -2);
            draw_button_id_hint_near(r1_rect, L"B6", -2);
            draw_button_id_hint_near(l2_rect, L"B7", -2);
            draw_button_id_hint_near(r2_rect, L"B8", -2);

            draw_rect_marker(0.20, 0.38, 18, 24, dpad_up, L"U");
            draw_rect_marker(0.20, 0.62, 18, 24, dpad_down, L"D");
            draw_rect_marker(0.12, 0.50, 24, 18, dpad_left, L"L");
            draw_rect_marker(0.28, 0.50, 24, 18, dpad_right, L"R");
            draw_round_marker(0.20, 0.50, 6, (dpad_up || dpad_down || dpad_left || dpad_right), L"");

            CRect l3_rect = draw_stick(0.34, 0.72,
                                       l3_axis_x_present, l3_axis_x_norm,
                                       l3_axis_y_present, l3_axis_y_norm,
                                       btn_on(11), L"L3");
            CRect r3_rect = draw_stick(0.66, 0.72, state.z_present, state.z_norm, state.rz_present, state.rz_norm, btn_on(12), L"R3");
            draw_button_id_hint_near(l3_rect, L"B11", 0);
            draw_button_id_hint_near(r3_rect, L"B12", 0);

            CRect sel_rect = draw_rect_marker(0.41, 0.50, 52, 20, btn_on(9), L"SELECT");
            CRect sta_rect = draw_rect_marker(0.59, 0.50, 62, 20, btn_on(10), L"START");
            draw_button_id_hint_near(sel_rect, L"B9", 0);
            draw_button_id_hint_near(sta_rect, L"B10", 0);

            // ABXY in common Xbox-style diamond: Y(top), A(bottom), X(left), B(right).
            CPoint x_pt = map_pt(0.70, 0.50);
            CPoint a_pt = map_pt(0.78, 0.58);
            CPoint b_pt = map_pt(0.86, 0.50);
            CPoint y_pt = map_pt(0.78, 0.42);
            draw_round_marker(0.70, 0.50, marker_r, btn_on(1), L"X");
            draw_round_marker(0.78, 0.58, marker_r, btn_on(2), L"A");
            draw_round_marker(0.86, 0.50, marker_r, btn_on(3), L"B");
            draw_round_marker(0.78, 0.42, marker_r, btn_on(4), L"Y");
            CRect x_rect(x_pt.x - marker_r, x_pt.y - marker_r, x_pt.x + marker_r + 1, x_pt.y + marker_r + 1);
            CRect a_rect(a_pt.x - marker_r, a_pt.y - marker_r, a_pt.x + marker_r + 1, a_pt.y + marker_r + 1);
            CRect b_rect(b_pt.x - marker_r, b_pt.y - marker_r, b_pt.x + marker_r + 1, b_pt.y + marker_r + 1);
            CRect y_rect(y_pt.x - marker_r, y_pt.y - marker_r, y_pt.x + marker_r + 1, y_pt.y + marker_r + 1);
            draw_button_id_hint_near(x_rect, L"B1", 0);
            draw_button_id_hint_near(a_rect, L"B2", 0);
            draw_button_id_hint_near(b_rect, L"B3", 0);
            draw_button_id_hint_near(y_rect, L"B4", 0);

            if (state.buttons.size() > 12) {
                int extra_pressed = 0;
                for (size_t i = 12; i < state.buttons.size(); ++i) {
                    if (i < state.buttons_known.size() && state.buttons_known[i] && state.buttons[i] != 0) {
                        ++extra_pressed;
                    }
                }
                if (extra_pressed > 0) {
                    wchar_t extra_buf[64] = {};
                    swprintf_s(extra_buf, L"+%d extra button(s)", extra_pressed);
                    CRect extra_label(draw_area.left + 8, draw_area.bottom - 18, draw_area.right - 8, draw_area.bottom - 2);
                    dc->SetTextColor(RGB(30, 41, 59));
                    dc->DrawText(extra_buf, &extra_label, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                }
            }
        }
    }
}

void CRxPanel::DrawRawMappingTable(CDC* dc, const CRect& area, const std::vector<std::wstring>& lines) {
    if (!dc || area.Width() <= 0 || area.Height() <= 0) {
        return;
    }

    CRect frame = area;
    frame.DeflateRect(2, 2);
    if (frame.Width() < 120 || frame.Height() < 40) {
        return;
    }

    dc->FillSolidRect(frame, RGB(248, 250, 252));
    dc->DrawEdge(frame, EDGE_ETCHED, BF_RECT);

    CRect titleRect(frame.left + 8, frame.top + 3, frame.right - 8, frame.top + 20);
    dc->SetBkMode(TRANSPARENT);
    dc->SelectObject(&m_uiFont);
    dc->SetTextColor(RGB(15, 23, 42));
    dc->DrawText(L"Descriptor Field Mapping (raw bit offsets unavailable)", &titleRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    CRect body(frame.left + 8, titleRect.bottom + 2, frame.right - 8, frame.bottom - 6);
    dc->SelectObject(&m_monoFont);
    TEXTMETRIC tm = {};
    dc->GetTextMetrics(&tm);
    int line_height = tm.tmHeight + 2;
    if (line_height <= 0) {
        line_height = 14;
    }
    int max_lines = body.Height() / line_height;
    if (max_lines < 1) {
        max_lines = 1;
    }

    if (lines.empty()) {
        dc->DrawText(L"(no mapping)", &body, DT_LEFT | DT_TOP | DT_SINGLELINE);
        return;
    }

    for (int i = 0; i < max_lines && i < static_cast<int>(lines.size()); ++i) {
        CRect row(body.left, body.top + i * line_height, body.right, body.top + (i + 1) * line_height);
        dc->DrawText(lines[static_cast<size_t>(i)].c_str(), &row, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
}

