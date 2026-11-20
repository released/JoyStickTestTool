#include "rx_panel.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <sstream>

#pragma comment(lib, "msimg32.lib")

namespace {

const int kSaveCheckId = 3001;
const int kTimestampCheckId = 3002;
const int kClearId = 3003;
const int kSwapDpadL3Id = 3004;
const int kRxByteBase = 6000;
const int kRxCopyBase = 7000;
const UINT_PTR kUiTimerId = 1;


std::wstring BytesToHex(const unsigned char* data, size_t length) {
    std::wstringstream ss;
    ss << std::uppercase << std::hex;
    for (size_t i = 0; i < length; ++i) {
        if (i > 0) {
            ss << L' ';
        }
        ss.width(2);
        ss.fill(L'0');
        ss << static_cast<int>(data[i]);
    }
    return ss.str();
}

bool CopyTextToClipboard(const std::wstring& text) {
    if (text.empty()) {
        return false;
    }
    if (!OpenClipboard(nullptr)) {
        return false;
    }
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!data) {
        CloseClipboard();
        return false;
    }
    void* ptr = GlobalLock(data);
    if (!ptr) {
        GlobalFree(data);
        CloseClipboard();
        return false;
    }
    memcpy(ptr, text.c_str(), bytes);
    GlobalUnlock(data);
    SetClipboardData(CF_UNICODETEXT, data);
    CloseClipboard();
    return true;
}

}

BEGIN_MESSAGE_MAP(CRxPanel, CWnd)
    ON_WM_CREATE()
    ON_WM_SIZE()
    ON_WM_PAINT()
    ON_WM_ERASEBKGND()
    ON_WM_DESTROY()
    ON_WM_TIMER()
    ON_BN_CLICKED(kSaveCheckId, &CRxPanel::OnSaveLogClicked)
    ON_BN_CLICKED(kTimestampCheckId, &CRxPanel::OnTimestampClicked)
    ON_BN_CLICKED(kClearId, &CRxPanel::OnClearClicked)
    ON_BN_CLICKED(kSwapDpadL3Id, &CRxPanel::OnSwapDpadL3Clicked)
    ON_CONTROL_RANGE(BN_CLICKED, kRxCopyBase, kRxCopyBase + 9, &CRxPanel::OnCopyRowClicked)
END_MESSAGE_MAP()

bool CRxPanel::Create(CWnd* parent) {
    CString class_name = AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursor(nullptr, IDC_ARROW),
                                            reinterpret_cast<HBRUSH>(COLOR_3DFACE + 1), nullptr);
    return CWnd::CreateEx(0, class_name, L"RxPanel",
                          WS_CHILD | WS_VISIBLE | WS_BORDER | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                          CRect(0, 0, 0, 0), parent, 0);
}

int CRxPanel::OnCreate(LPCREATESTRUCT lpCreateStruct) {
    if (CWnd::OnCreate(lpCreateStruct) == -1) {
        return -1;
    }

    CClientDC dc(this);
    int font_height = -MulDiv(9, dc.GetDeviceCaps(LOGPIXELSY), 72);
    m_uiFont.CreateFontW(font_height, 0, 0, 0, FW_NORMAL, FALSE, FALSE, 0, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                         DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    m_monoFont.CreateFontW(font_height, 0, 0, 0, FW_NORMAL, FALSE, FALSE, 0, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           FIXED_PITCH | FF_MODERN, L"Consolas");

    m_saveCheck.Create(L"Save to log", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                       CRect(0, 0, 0, 0), this, kSaveCheckId);
    m_saveCheck.SetFont(&m_uiFont);
    m_timestampCheck.Create(L"Add timestamp", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                            CRect(0, 0, 0, 0), this, kTimestampCheckId);
    m_timestampCheck.SetFont(&m_uiFont);
    m_clearButton.Create(L"Clear Data", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                         CRect(0, 0, 0, 0), this, kClearId);
    m_clearButton.SetFont(&m_uiFont);
    m_swapDpadL3Check.Create(L"Swap DPad <-> L3", WS_CHILD | BS_AUTOCHECKBOX,
                             CRect(0, 0, 0, 0), this, kSwapDpadL3Id);
    m_swapDpadL3Check.SetFont(&m_uiFont);
    m_swapDpadL3Check.SetCheck(BST_CHECKED);
    m_swapDpadL3Enabled = true;

    m_tooltip.Create(this, TTS_ALWAYSTIP);
    m_tooltip.SetMaxTipWidth(260);
    m_tooltip.AddTool(&m_saveCheck, L"Write TX/RX data to log file");
    m_tooltip.AddTool(&m_timestampCheck, L"Prefix RX lines with timestamp");
    m_tooltip.AddTool(&m_clearButton, L"Clear all RX rows");
    m_tooltip.AddTool(&m_swapDpadL3Check, L"Checked: X/Y -> UDLR, POV -> L3");

    for (int row = 0; row < kRowCount; ++row) {
        for (int col = 0; col < kByteCount; ++col) {
            int id = kRxByteBase + row * kByteCount + col;
            m_cells[row][col].Create(WS_CHILD | WS_VISIBLE | WS_BORDER | ES_CENTER | ES_READONLY | WS_DISABLED,
                                     CRect(0, 0, 0, 0), this, id);
            m_cells[row][col].SetFont(&m_monoFont);
            m_cells[row][col].SetWindowTextW(L"");
        }
        int copy_id = kRxCopyBase + row;
        m_copyButtons[row].Create(L"Copy", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                  CRect(0, 0, 0, 0), this, copy_id);
        m_copyButtons[row].SetFont(&m_uiFont);
        m_copyButtons[row].EnableWindow(FALSE);
        m_tooltip.AddTool(&m_copyButtons[row], L"Copy this RX row as hex bytes");
    }

    m_device = nullptr;


    m_logEnabled = false;
    m_timestampEnabled = false;
    m_lastJoystickSummary = L"unavailable";
    m_lastVisualState = HidJoystickVisualState{};
    m_lastRawMappingLines.push_back(L"(waiting for descriptor mapping)");
    m_rxEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    InitializeCriticalSection(&m_payloadLock);

    if (!m_uiTimer) {
        m_uiTimer = SetTimer(kUiTimerId, 50, nullptr);
    }
    return 0;
}

void CRxPanel::OnSize(UINT nType, int cx, int cy) {
    CWnd::OnSize(nType, cx, cy);
    LayoutControls(cx, cy);
}

void CRxPanel::LayoutControls(int cx, int cy) {
    const int margin = 10;
    const int header_height = 16;
    const int gap = 8;
    const int control_height = 24;
    const int copy_gap = 6;

    int width = cx - margin * 2;
    if (width < 0) {
        width = 0;
    }

    const int content_top = margin + header_height;

    CClientDC dc(this);
    dc.SelectObject(&m_monoFont);
    TEXTMETRIC tm = {};
    dc.GetTextMetrics(&tm);
    int min_row_height = tm.tmHeight + 6;
    m_headerHeight = tm.tmHeight + 4;
    m_timestampWidth = dc.GetTextExtent(L"00:00:00.000 ").cx + 4;
    m_rowLabelWidth = dc.GetTextExtent(L"No.10").cx + 8;
    if (m_rowLabelWidth < 24) {
        m_rowLabelWidth = 24;
    }

    const int tx_check_width = 70;
    const int tx_gap = 6;
    const int tx_button_width = 90;

    CString handshakeText(L"Enable Handshake (Send 1)");
    dc.SelectObject(&m_uiFont);
    int handshake_text_width = dc.GetTextExtent(handshakeText).cx + 26;
    int handshake_base_width = tx_button_width * 2 + tx_gap;
    int handshake_extra = handshake_text_width > handshake_base_width ? (handshake_text_width - handshake_base_width) : 0;

    int edit_width = width - tx_check_width - tx_button_width * 2 - tx_gap * 3 - handshake_extra;
    if (edit_width < 120) {
        edit_width = 120;
    }
    if (m_hasExternalGrid) {
        m_dataStartX = m_externalStartX;
        m_cellWidthBase = m_externalCellBase;
        m_cellWidthExtra = m_externalCellExtra;
        if (m_externalRowHeight > 0) {
            m_rowHeight = m_externalRowHeight;
        } else {
            m_rowHeight = min_row_height;
        }
        if (m_externalRowGap > 0) {
            m_rowGap = m_externalRowGap;
        } else {
            m_rowGap = 6;
        }
    } else {
        m_dataStartX = margin + tx_check_width + tx_gap;
        m_cellWidthBase = edit_width / 64;
        m_cellWidthExtra = edit_width % 64;
        if (m_cellWidthBase < 8) {
            m_cellWidthBase = 8;
            m_cellWidthExtra = 0;
        }
        m_rowHeight = min_row_height;
        m_rowGap = 6;
    }

    const int bottom_limit = cy - margin;
    int available_for_block = bottom_limit - content_top;
    if (available_for_block < 0) {
        available_for_block = 0;
    }

    int mapping_height = 72;
    const int min_mapping_height = 40;
    if (mapping_height > available_for_block) {
        mapping_height = available_for_block;
    }

    int grid_height = m_rowHeight * 10 + m_rowGap * 9;
    int reserved_without_grid = mapping_height + gap + control_height + gap + m_headerHeight + 4;
    int rows_available = available_for_block - reserved_without_grid;
    if (rows_available < 0) {
        rows_available = 0;
    }

    if (!m_hasExternalGrid && rows_available > 0 && grid_height > rows_available) {
        int gap_override = m_rowGap;
        int available = rows_available - gap_override * 9;
        if (available < 10) {
            gap_override = 2;
            available = rows_available - gap_override * 9;
        }
        if (available > 0) {
            int shrink_height = available / 10;
            if (shrink_height < m_rowHeight) {
                m_rowHeight = shrink_height;
                if (m_rowHeight < 8) {
                    m_rowHeight = 8;
                }
            }
        }
        m_rowGap = gap_override;
        grid_height = m_rowHeight * 10 + m_rowGap * 9;
    }

    int mapping_max = available_for_block - (control_height + gap + m_headerHeight + 4 + grid_height);
    if (mapping_max < min_mapping_height) {
        mapping_max = min_mapping_height;
    }
    if (mapping_height > mapping_max) {
        mapping_height = mapping_max;
    }
    if (mapping_height < min_mapping_height) {
        mapping_height = min_mapping_height;
    }

    int block_height = mapping_height + gap + control_height + gap + m_headerHeight + 4 + grid_height;
    if (block_height > available_for_block) {
        int overflow = block_height - available_for_block;
        mapping_height -= overflow;
        if (mapping_height < min_mapping_height) {
            mapping_height = min_mapping_height;
        }
        block_height = mapping_height + gap + control_height + gap + m_headerHeight + 4 + grid_height;
    }

    int block_top = bottom_limit - block_height;
    if (block_top < content_top) {
        block_top = content_top;
    }

    int mapping_top = block_top;
    int control_top = mapping_top + mapping_height + gap;
    int header_top = control_top + control_height + gap;

    m_mappingRect = CRect(margin, mapping_top, margin + width, mapping_top + mapping_height);

    m_headerRect = CRect(margin, header_top, margin + width, header_top + m_headerHeight);
    int grid_top = m_headerRect.bottom + 4;
    m_gridRect = CRect(margin, grid_top, margin + width, grid_top + grid_height);

    int check_width = 140;
    m_saveCheck.MoveWindow(margin, control_top, check_width, control_height);
    m_timestampCheck.MoveWindow(margin + check_width + gap, control_top, check_width + 20, control_height);
    m_clearButton.MoveWindow(margin + check_width * 2 + gap * 2 + 20, control_top, 110, control_height);

    int visual_bottom = mapping_top - gap;
    if (visual_bottom < content_top) {
        visual_bottom = content_top;
    }
    m_visualRect = CRect(margin, content_top, margin + width, visual_bottom);
    CRect gamepad_panel;
    CRect gamepad_draw_area;
    if (CalcGamepadPanelRects(m_visualRect, &gamepad_panel, &gamepad_draw_area)) {
        const int check_x = gamepad_panel.left + 8;
        const int check_y = gamepad_panel.top + 22;
        int check_w = gamepad_panel.Width() - 16;
        if (check_w > 170) {
            check_w = 170;
        }
        if (check_w < 120) {
            check_w = 120;
        }
        m_swapDpadL3Check.MoveWindow(check_x, check_y, check_w, 18);
        m_swapDpadL3Check.ShowWindow(SW_SHOW);
    } else {
        m_swapDpadL3Check.ShowWindow(SW_HIDE);
    }

    int data_end = m_dataStartX + m_cellWidthBase * 64 + m_cellWidthExtra;
    int max_data_end = m_gridRect.right - m_copyButtonWidth - copy_gap - 2;
    if (max_data_end < m_dataStartX) {
        max_data_end = m_dataStartX;
    }
    if (data_end > max_data_end) {
        data_end = max_data_end;
    }
    if (data_end < m_dataStartX) {
        data_end = m_dataStartX;
    }
    m_dataEndX = data_end;
    m_copyButtonX = m_dataEndX + copy_gap;
    if (m_copyButtonX + m_copyButtonWidth > m_gridRect.right - 1) {
        m_copyButtonX = m_gridRect.right - m_copyButtonWidth - 1;
    }
    if (m_copyButtonX < m_gridRect.left + m_rowLabelWidth + 2) {
        m_copyButtonX = m_gridRect.left + m_rowLabelWidth + 2;
    }

    for (int row = 0; row < kRowCount; ++row) {
        int row_top = m_gridRect.top + row * (m_rowHeight + m_rowGap);
        int x = m_dataStartX;
        for (int col = 0; col < kByteCount; ++col) {
            int cell_width = m_cellWidthBase + (col < m_cellWidthExtra ? 1 : 0);
            if (x >= data_end) {
                break;
            }
            m_cells[row][col].MoveWindow(x, row_top, cell_width, m_rowHeight);
            x += cell_width;
        }
        m_copyButtons[row].MoveWindow(m_copyButtonX, row_top, m_copyButtonWidth, m_rowHeight);
    }
}

void CRxPanel::OnPaint() {
    CPaintDC paint_dc(this);
    CRect rect;
    GetClientRect(&rect);
    if (rect.Width() <= 0 || rect.Height() <= 0) {
        return;
    }

    CDC mem_dc;
    mem_dc.CreateCompatibleDC(&paint_dc);
    CBitmap back_buffer;
    back_buffer.CreateCompatibleBitmap(&paint_dc, rect.Width(), rect.Height());
    CBitmap* old_bitmap = mem_dc.SelectObject(&back_buffer);

    TRIVERTEX verts[2] = {};
    verts[0].x = rect.left;
    verts[0].y = rect.top;
    verts[0].Red = static_cast<COLOR16>(248 << 8);
    verts[0].Green = static_cast<COLOR16>(250 << 8);
    verts[0].Blue = static_cast<COLOR16>(252 << 8);
    verts[1].x = rect.right;
    verts[1].y = rect.bottom;
    verts[1].Red = static_cast<COLOR16>(226 << 8);
    verts[1].Green = static_cast<COLOR16>(232 << 8);
    verts[1].Blue = static_cast<COLOR16>(240 << 8);
    GRADIENT_RECT grad = { 0, 1 };
    ::GradientFill(mem_dc.GetSafeHdc(), verts, 2, &grad, 1, GRADIENT_FILL_RECT_V);

    mem_dc.DrawEdge(&rect, EDGE_SUNKEN, BF_RECT);

    const int title_height = 16;
    CRect titleRect(rect.left + 10, rect.top + 4, rect.right - 10, rect.top + 4 + title_height);
    mem_dc.SetBkMode(TRANSPARENT);
    mem_dc.SelectObject(&m_uiFont);
    mem_dc.SetTextColor(RGB(15, 23, 42));
    std::wstring state_title = L"RX: Idle";
    if (m_rxState == RxReceiving) {
        state_title = L"RX: Receiving";
    } else if (m_rxState == RxTimeout) {
        state_title = L"RX: Timeout";
    } else if (m_cleared) {
        state_title = L"RX: Idle (cleared)";
    }
    HidJoystickVisualState visual_state;
    std::vector<std::wstring> mapping_lines;
    EnterCriticalSection(&m_payloadLock);
    visual_state = m_lastVisualState;
    mapping_lines = m_lastRawMappingLines;
    LeaveCriticalSection(&m_payloadLock);
    ExpireJoystickSamples(&visual_state, GetTickCount64());
    if (visual_state.descriptor_only) state_title += L" | Descriptor preview; awaiting input";
    else if (visual_state.stale) state_title += L" | Last input stale/partial";
    else if (!visual_state.valid) state_title += L" | Input unavailable";
    mem_dc.DrawText(state_title.c_str(), titleRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    if (m_visualRect.Width() > 0 && m_visualRect.Height() > 0) {
        DrawJoystickVisualizer(&mem_dc, m_visualRect, visual_state);
    }
    if (m_mappingRect.Width() > 0 && m_mappingRect.Height() > 0) {
        DrawRawMappingTable(&mem_dc, m_mappingRect, mapping_lines);
    }

    if (m_headerRect.Width() > 0 && m_gridRect.Width() > 0) {
        mem_dc.SelectObject(&m_monoFont);
        mem_dc.SetTextColor(RGB(15, 23, 42));

        int data_start = m_dataStartX;
        int data_end = m_dataEndX;
        if (data_end <= data_start) {
            int data_width = m_cellWidthBase * 64 + m_cellWidthExtra;
            data_end = data_start + data_width;
            if (data_end > m_gridRect.right - 2) {
                data_end = m_gridRect.right - 2;
            }
        }

        CRect header_band(data_start - 2, m_headerRect.top, data_end + 2, m_headerRect.bottom);
        mem_dc.FillSolidRect(&header_band, RGB(226, 232, 240));
        CPen hpen(PS_SOLID, 1, RGB(203, 213, 225));
        CPen* old_hpen = mem_dc.SelectObject(&hpen);
        mem_dc.MoveTo(header_band.left, header_band.bottom - 1);
        mem_dc.LineTo(header_band.right, header_band.bottom - 1);
        mem_dc.SelectObject(old_hpen);

        int x = data_start;
        for (int i = 0; i < 64; ++i) {
            int cell_width = m_cellWidthBase + (i < m_cellWidthExtra ? 1 : 0);
            CRect cell(x, m_headerRect.top, x + cell_width, m_headerRect.bottom);
            wchar_t buf[4] = {};
            swprintf_s(buf, L"%u", i);
            mem_dc.DrawText(buf, &cell, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            x += cell_width;
            if (x >= data_end) {
                break;
            }
        }

        mem_dc.SetTextColor(RGB(15, 23, 42));
        for (int row = 0; row < kRowCount; ++row) {
            int row_top = m_gridRect.top + row * (m_rowHeight + m_rowGap);
            if (row_top >= m_gridRect.bottom) {
                break;
            }
            wchar_t idx_buf[8] = {};
            swprintf_s(idx_buf, L"No.%d", row + 1);
            CRect idx_rect(m_gridRect.left + 2, row_top, m_gridRect.left + 2 + m_rowLabelWidth, row_top + m_rowHeight);
            mem_dc.DrawText(idx_buf, &idx_rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
    }

    paint_dc.BitBlt(0, 0, rect.Width(), rect.Height(), &mem_dc, 0, 0, SRCCOPY);
    mem_dc.SelectObject(old_bitmap);
}

BOOL CRxPanel::OnEraseBkgnd(CDC* pDC) {
    (void)pDC;
    return TRUE;
}

BOOL CRxPanel::PreTranslateMessage(MSG* pMsg) {
    if (m_tooltip.GetSafeHwnd()) {
        m_tooltip.RelayEvent(pMsg);
    }
    return CWnd::PreTranslateMessage(pMsg);
}

void CRxPanel::OnDestroy() {
    StopCapture();
    if (m_uiTimer) {
        KillTimer(m_uiTimer);
        m_uiTimer = 0;
    }
    if (m_rxEvent) {
        CloseHandle(m_rxEvent);
        m_rxEvent = nullptr;
    }
    DeleteCriticalSection(&m_payloadLock);

    CWnd::OnDestroy();
}

void CRxPanel::SetDevice(HidDevice* device) {
    m_device = device;
    EnterCriticalSection(&m_payloadLock);
    m_lastRawMappingLines.clear();
    m_lastRawMappingLines.push_back(L"(waiting for descriptor mapping)");
    LeaveCriticalSection(&m_payloadLock);
}

bool CRxPanel::StartCapture() {
    if (!IsCaptureStopped()) return false;
    ClearData();
    ++m_generation;
    m_received = 0;
    m_lastRxTick = 0;
    m_captureError.clear();
    m_removalNotified = false;
    m_captureStopping = false;
    if (m_device && m_device->IsOpen()) {
        std::vector<std::wstring> lines;
        if (!m_device->GetJoystickMappingLines(&lines) || lines.empty()) {
            lines.push_back(L"(descriptor mapping unavailable)");
        }
        EnterCriticalSection(&m_payloadLock);
        m_lastRawMappingLines = lines;
        LeaveCriticalSection(&m_payloadLock);
        InvalidateRect(m_mappingRect, FALSE);
    }
    m_rxState = RxIdle;

    m_capture = std::make_unique<joystick::RxCapture>(m_device, m_generation, m_logger);
    m_capture->SetLogging(m_logEnabled.load(), m_timestampEnabled.load());
    if (!m_capture->Start()) { m_captureStopping = true; return false; }
    return true;
}

void CRxPanel::StopCapture() {
    if (!m_captureStopping) ++m_generation;
    m_captureStopping = true;
    if (m_capture) m_capture->RequestStop();
    m_rxState = RxIdle;
}

bool CRxPanel::IsCaptureStopped() {
    if (!m_capture) return true;
    if (!m_capture->Finished()) return false;
    m_capture.reset();
    return true;
}

std::wstring CRxPanel::BuildJoystickSummary(const HidJoystickVisualState& state) const {
    if (!state.valid) {
        return state.descriptor_only ? L"descriptor preview; awaiting input" : (state.stale ? L"last input stale" : L"unavailable");
    }

    auto axis_text = [](bool present, LONG raw) {
        if (!present) {
            return std::wstring(L"-");
        }
        return std::to_wstring(raw);
    };

    std::wstring pressed;
    for (size_t i = 0; i < state.buttons.size(); ++i) {
        if (i < state.buttons_known.size() && state.buttons_known[i] && state.buttons[i] != 0) {
            if (!pressed.empty()) {
                pressed += L",";
            }
            pressed += std::to_wstring(i + 1);
        }
    }
    if (pressed.empty()) {
        pressed = L"none";
    }

    std::wstring pov = PovText(state);

    std::wstring btn_span = state.buttons.empty() ? L"(none)" : (L"(1-" + std::to_wstring(state.buttons.size()) + L")");
    std::wstring result = L"X=" + axis_text(state.x_present, state.x_raw) + L" Y=" + axis_text(state.y_present, state.y_raw) +
        L" Z=" + axis_text(state.z_present, state.z_raw) + L" Rz=" + axis_text(state.rz_present, state.rz_raw) +
        L" POV=" + pov + L" BTN" + btn_span + L"=" + pressed;
    if (state.buttons_known.empty() || std::find(state.buttons_known.begin(), state.buttons_known.end(), 0) != state.buttons_known.end()) result += L" [buttons unavailable/partial]";
    if (state.stale) result += L" [stale]";
    return result;
}

void CRxPanel::OnSaveLogClicked() {
    bool enabled = (m_saveCheck.GetCheck() == BST_CHECKED);
    if (enabled && !m_logEnabled) m_logger->RequestNewBudget();
    m_logEnabled = enabled;
    if (m_capture) m_capture->SetLogging(enabled, m_timestampEnabled.load());
}

void CRxPanel::OnTimestampClicked() {
    m_timestampEnabled = (m_timestampCheck.GetCheck() == BST_CHECKED);
    if (m_capture) m_capture->SetLogging(m_logEnabled.load(), m_timestampEnabled.load());
    InvalidateRect(m_headerRect, FALSE);
    InvalidateRect(m_gridRect, FALSE);
}

void CRxPanel::OnClearClicked() {
    ClearData();
}

void CRxPanel::OnSwapDpadL3Clicked() {
    m_swapDpadL3Enabled = (m_swapDpadL3Check.GetCheck() == BST_CHECKED);
    InvalidateRect(m_visualRect, FALSE);
}

void CRxPanel::OnCopyRowClicked(UINT nID) {
    int row = static_cast<int>(nID) - kRxCopyBase;
    if (row < 0 || row >= kRowCount) {
        return;
    }
    if (row >= static_cast<int>(m_rows.size()) || m_rows[static_cast<size_t>(row)].length == 0) {
        return;
    }
    const auto& data = m_rows[static_cast<size_t>(row)].data;
    std::wstring text = BytesToHex(data.data(), m_rows[static_cast<size_t>(row)].length);
    CopyTextToClipboard(text);
}

void CRxPanel::OnTimer(UINT_PTR nIDEvent) {
    if (nIDEvent == kUiTimerId) {
        ProcessPendingPayloads();
        return;
    }
    CWnd::OnTimer(nIDEvent);
}

bool CRxPanel::WaitForPayload(const std::vector<unsigned char>& payload, DWORD timeout_ms) {
    if (!m_rxEvent) {
        return false;
    }
    if (payload.size() < 64) {
        return false;
    }
    DWORD remaining = timeout_ms;
    DWORD start_tick = GetTickCount();
    while (remaining > 0) {
        DWORD wait = WaitForSingleObject(m_rxEvent, remaining);
        if (wait == WAIT_TIMEOUT) {
            return false;
        }
        if (wait != WAIT_OBJECT_0) {
            return false;
        }
        std::vector<unsigned char> last;
        EnterCriticalSection(&m_payloadLock);
        last = m_lastPayload;
        LeaveCriticalSection(&m_payloadLock);
        if (last.size() >= 64 && std::equal(payload.begin(), payload.begin() + 64, last.begin())) {
            return true;
        }
        DWORD now = GetTickCount();
        DWORD elapsed = now - start_tick;
        if (elapsed >= timeout_ms) {
            return false;
        }
        remaining = timeout_ms - elapsed;
    }
    return false;
}

bool CRxPanel::GetLastPayloadHex(std::wstring* out_text) {
    if (!out_text) {
        return false;
    }
    std::vector<unsigned char> payload;
    EnterCriticalSection(&m_payloadLock);
    payload = m_lastPayload;
    LeaveCriticalSection(&m_payloadLock);

    if (payload.empty()) {
        out_text->clear();
        return false;
    }
    *out_text = BytesToHex(payload.data(), payload.size());
    return true;
}

bool CRxPanel::GetLastPayload(std::vector<unsigned char>* out_payload) {
    if (!out_payload) {
        return false;
    }
    EnterCriticalSection(&m_payloadLock);
    *out_payload = m_lastPayload;
    LeaveCriticalSection(&m_payloadLock);

    if (out_payload->empty()) {
        out_payload->clear();
        return false;
    }
    return true;
}

bool CRxPanel::GetLatestJoystickSummary(std::wstring* out_text) {
    if (!out_text) {
        return false;
    }
    EnterCriticalSection(&m_payloadLock);
    *out_text = m_lastJoystickSummary;
    LeaveCriticalSection(&m_payloadLock);
    if (m_lastRxTick && GetTickCount64() - m_lastRxTick > 1000) *out_text += L" [stale]";
    return !out_text->empty();
}

void CRxPanel::SetDescriptorPreview(const HidJoystickVisualState& state,
                                    const std::vector<std::wstring>& mapping_lines) {
    m_descriptorPreview = state;
    m_descriptorMapping = mapping_lines;
    std::vector<std::wstring> lines = mapping_lines;
    if (lines.empty()) {
        lines.push_back(L"(waiting for descriptor mapping)");
    }
    std::wstring summary = BuildJoystickSummary(state);

    EnterCriticalSection(&m_payloadLock);
    m_lastVisualState = state;
    m_lastRawMappingLines = lines;
    m_lastJoystickSummary = summary;
    LeaveCriticalSection(&m_payloadLock);

    if (GetSafeHwnd()) {
        InvalidateRect(m_visualRect, FALSE);
        InvalidateRect(m_mappingRect, FALSE);
    }
}

bool CRxPanel::IsLogEnabled() const {
    return m_saveCheck.GetCheck() == BST_CHECKED;
}

bool CRxPanel::IsTimestampEnabled() const {
    return m_timestampCheck.GetCheck() == BST_CHECKED;
}

void CRxPanel::SetLogEnabled(bool enabled) {
    m_saveCheck.SetCheck(enabled ? BST_CHECKED : BST_UNCHECKED);
    m_logEnabled = enabled;
    if (m_capture) m_capture->SetLogging(enabled, m_timestampEnabled.load());
}

void CRxPanel::SetTimestampEnabled(bool enabled) {
    m_timestampCheck.SetCheck(enabled ? BST_CHECKED : BST_UNCHECKED);
    m_timestampEnabled = enabled;
    if (m_capture) m_capture->SetLogging(m_logEnabled.load(), enabled);
    InvalidateRect(m_headerRect, FALSE);
    InvalidateRect(m_gridRect, FALSE);
}

void CRxPanel::SetExternalGridMetrics(int start_x, int cell_base, int cell_extra, int row_height, int row_gap) {
    if (start_x <= 0 || cell_base <= 0) {
        return;
    }
    m_hasExternalGrid = true;
    m_externalStartX = start_x;
    m_externalCellBase = cell_base;
    m_externalCellExtra = cell_extra < 0 ? 0 : cell_extra;
    m_externalRowHeight = row_height;
    m_externalRowGap = row_gap;

    if (GetSafeHwnd()) {
        CRect rect;
        GetClientRect(&rect);
        LayoutControls(rect.Width(), rect.Height());
        Invalidate(FALSE);
    }
}

void CRxPanel::SetControlsEnabled(bool enabled) {
    m_saveCheck.EnableWindow(TRUE);
    m_timestampCheck.EnableWindow(TRUE);
    (void)enabled;
}

void CRxPanel::SetClearEnabled(bool enabled) {
    m_clearButton.EnableWindow(enabled);
}

void CRxPanel::ClearData() {
    m_rows.clear();
    EnterCriticalSection(&m_payloadLock);
    m_lastPayload.clear();
    m_lastJoystickSummary = BuildJoystickSummary(m_descriptorPreview);
    m_lastVisualState = m_descriptorPreview;
    m_lastRawMappingLines = m_descriptorMapping;
    LeaveCriticalSection(&m_payloadLock);
    m_cleared = true;
    UpdateGridControls();
    SetRxState(RxIdle);
    Invalidate(FALSE);
}

void CRxPanel::ProcessPendingPayloads() {
    if (!m_capture || m_captureStopping) return;
    auto batch = m_capture->Drain();
    if (batch.generation != m_generation) return;
    m_captureError = batch.error;
    if (batch.log_failed) {
        m_logEnabled = false;
        m_saveCheck.SetCheck(BST_UNCHECKED);
    }
    if (batch.rejected && batch.frames.empty()) {
        EnterCriticalSection(&m_payloadLock);
        m_lastVisualState.stale = true;
        m_lastJoystickSummary = BuildJoystickSummary(m_lastVisualState) + L" [rejected=" + std::to_wstring(batch.rejected) + L"]";
        LeaveCriticalSection(&m_payloadLock);
        InvalidateRect(m_visualRect, FALSE);
    }
    if (!batch.frames.empty()) {
        m_cleared = false;
        m_received = batch.received;
        m_lastRxTick = batch.last_rx_tick;
        EnterCriticalSection(&m_payloadLock);
        const auto& latest = batch.frames.back();
        m_lastPayload.assign(latest.data.begin(), latest.data.begin() + latest.length);
        m_lastVisualState = batch.visual;
        m_lastJoystickSummary = BuildJoystickSummary(batch.visual);
        if (latest.truncated) m_lastJoystickSummary += L" [raw display truncated to 64 bytes]";
        m_lastJoystickSummary += L" [display evicted=" + std::to_wstring(batch.display_evicted) + L", rejected=" + std::to_wstring(batch.rejected) + L"]";
        LeaveCriticalSection(&m_payloadLock);
        if (m_rxEvent) SetEvent(m_rxEvent);
        for (auto& frame : batch.frames) {
            m_rows.push_back(std::move(frame));
            if (m_rows.size() > joystick::kDisplayRows) m_rows.pop_front();
        }
        UpdateGridControls();
        InvalidateRect(m_visualRect, FALSE);
        InvalidateRect(m_gridRect, FALSE);
        if (CWnd* parent = GetParent()) parent->SendMessage(MessageId(), RxCount, static_cast<LPARAM>(m_generation));
    }
    if (!batch.error.empty()) {
        if (CWnd* parent = GetParent()) parent->SendMessage(MessageId(), RxCount, static_cast<LPARAM>(m_generation));
    }
    if (m_capture && m_capture->Finished() && !m_removalNotified) {
        m_removalNotified = true;
        if (CWnd* parent = GetParent()) parent->SendMessage(MessageId(), RxDeviceRemoved, static_cast<LPARAM>(m_generation));
    }
}

void CRxPanel::UpdateGridControls() {
    if (!m_cells[0][0].GetSafeHwnd()) {
        return;
    }
    size_t row_count = m_rows.size();
    for (int row = 0; row < kRowCount; ++row) {
        bool valid = row < static_cast<int>(row_count) && m_rows[static_cast<size_t>(row)].length > 0;
        if (m_copyButtons[row].GetSafeHwnd()) {
            if ((m_copyButtons[row].IsWindowEnabled() != FALSE) != valid) m_copyButtons[row].EnableWindow(valid ? TRUE : FALSE);
        }
        for (int col = 0; col < kByteCount; ++col) {
            if (!valid || static_cast<size_t>(col) >= m_rows[static_cast<size_t>(row)].length) {
                if (m_cells[row][col].GetWindowTextLengthW()) m_cells[row][col].SetWindowTextW(L"");
                continue;
            }
            unsigned char value = m_rows[static_cast<size_t>(row)].data[static_cast<size_t>(col)];
            wchar_t buf[4] = {};
            swprintf_s(buf, L"%02X", value);
            CString current;
            m_cells[row][col].GetWindowTextW(current);
            if (current != buf) m_cells[row][col].SetWindowTextW(buf);
        }
    }
}

void CRxPanel::SetRxState(int state) {
    if (m_rxState == state) {
        return;
    }
    m_rxState = state;
    InvalidateRect(m_headerRect, FALSE);
}

int CRxPanel::GetPreferredHeight() const {
    const int margin = 10;
    const int title_height = 16;
    const int gap = 8;
    const int top_height = 24;
    const int visual_height = 150;
    const int mapping_height = 92;

    int header_height = m_headerHeight;
    int row_height = m_rowHeight;
    int row_gap = m_rowGap;
    if (header_height <= 0 || row_height <= 0) {
        CClientDC dc(const_cast<CRxPanel*>(this));
        CFont* old = dc.SelectObject(const_cast<CFont*>(&m_monoFont));
        TEXTMETRIC tm = {};
        if (dc.GetTextMetrics(&tm)) {
            header_height = tm.tmHeight + 4;
            row_height = tm.tmHeight + 6;
        } else {
            header_height = 16;
            row_height = 24;
        }
        dc.SelectObject(old);
    }

    int total = margin + title_height;
    total += top_height + gap;
    total += visual_height + gap;
    total += mapping_height + gap;
    total += header_height + 4;
    total += row_height * 10 + row_gap * 9;
    return total;
}
