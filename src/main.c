/*
 * main.c — SmartSpend Win32 GUI Application
 *
 * Native desktop expense tracker in pure C with:
 *  - User Login & Registration with per-user isolated storage
 *  - Dashboard with real-time stats and 12-month GDI bar chart
 *  - Transactions registry with Add, Edit, Delete, and per-entry History
 *  - Entry History tab & per-entry timeline modal
 *  - Budget Enforcer with color-coded threshold progress bars
 *  - Analytics & Insights breakdown
 *  - Predictive Forecasting & Interactive What-If Savings Simulator
 *  - Automated Recurring Bills engine
 *  - CSV and plaintext financial audit report export
 *  - Interactive CLI mode (--cli)
 */

#define WIN32_LEAN_AND_MEAN
#undef  UNICODE
#undef  _UNICODE
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "common.h"
#include "auth.h"
#include "gui.h"
#include "storage.h"
#include "transaction.h"
#include "category.h"
#include "insights.h"
#include "budget.h"
#include "history.h"
#include "chart.h"
#include "export.h"
#include "cli.h"

#define CLS_MAIN    "SmartSpendMain"
#define CLS_CONTENT "SmartSpendContent"
#define CLS_DIALOG  "SmartSpendDialog"

/* ── Forward declarations ─────────────────────────────── */
static LRESULT CALLBACK MainWndProc(HWND, UINT, WPARAM, LPARAM);
static LRESULT CALLBACK ContentWndProc(HWND, UINT, WPARAM, LPARAM);
static LRESULT CALLBACK AddTransWndProc(HWND, UINT, WPARAM, LPARAM);
static LRESULT CALLBACK SetBudgetWndProc(HWND, UINT, WPARAM, LPARAM);
static LRESULT CALLBACK EntryHistWndProc(HWND, UINT, WPARAM, LPARAM);
static LRESULT CALLBACK AuthWndProc(HWND, UINT, WPARAM, LPARAM);
static LRESULT CALLBACK VerifyEmailWndProc(HWND, UINT, WPARAM, LPARAM);
static LRESULT CALLBACK SmtpConfigWndProc(HWND, UINT, WPARAM, LPARAM);

/* ── Dialog control IDs ───────────────────────────────── */
#define DLG_DESC      1001
#define DLG_AMOUNT    1002
#define DLG_CATEGORY  1003
#define DLG_DATE      1004
#define DLG_RECURRING 1005
#define DLG_OK        1006
#define DLG_CANCEL    1007
#define DLG_CATCOMBO  1008
#define DLG_HIST_LV   1009

/* Auth dialog control IDs */
#define AUTH_TAB_LOGIN 1101
#define AUTH_TAB_REG   1102
#define AUTH_USER      1103
#define AUTH_NAME      1104
#define AUTH_EMAIL     1105
#define AUTH_PASS      1106
#define AUTH_PASS2     1107
#define AUTH_ERR       1108
#define AUTH_SUBMIT    1109
#define AUTH_EXIT      1110
#define AUTH_SMTP_BTN  1111
#define AUTH_LBL_USER  1112
#define AUTH_LBL_NAME  1113
#define AUTH_LBL_EMAIL 1114
#define AUTH_LBL_PASS  1115
#define AUTH_LBL_PASS2 1116

/* Verify email dialog control IDs */
#define VERIFY_CODE    1201
#define VERIFY_ERR     1202
#define VERIFY_OK      1203
#define VERIFY_RESEND  1204
#define VERIFY_OUTBOX  1205
#define VERIFY_BACK    1206
#define VERIFY_STATUS  1207

/* SMTP setup dialog control IDs */
#define SMTP_HOST      1301
#define SMTP_PORT      1302
#define SMTP_USER      1303
#define SMTP_PASS      1304
#define SMTP_SAVE      1305
#define SMTP_CANCEL    1306

typedef struct {
    int    editMode;
    int    txId;
    char   description[MAX_DESC_LEN];
    char   category[MAX_CAT_LEN];
    double amount;
    time_t date;
    int    isRecurring;
    int    confirmed;
} AddTransData;

typedef struct {
    char   category[MAX_CAT_LEN];
    double limit;
    int    confirmed;
} SetBudgetData;

typedef struct {
    int  txId;
    char title[192];
} EntryHistData;

typedef struct {
    int  isRegisterMode;
    int  authenticated;
    User user;
} AuthDialogData;

typedef struct {
    char username[MAX_USERNAME_LEN];
    char email[MAX_EMAIL_LEN];
    int  sentViaSmtp;
    int  verified;
    User user;
} VerifyDialogData;

static AddTransData     g_addData;
static SetBudgetData    g_budgetData;
static EntryHistData    g_entryHistData;
static AuthDialogData   g_authData;
static VerifyDialogData g_verifyData;

/* ── Sample data ──────────────────────────────────────── */
static void addSampleData(TransactionList *list) {
    time_t now    = time(NULL);
    time_t oneDay = 86400;

    addTransaction(list, "Grocery shopping",    "Food",          2500.0, now - oneDay * 2,  0);
    addTransaction(list, "Monthly rent",        "Housing",      12000.0, now - oneDay * 5,  1);
    addTransaction(list, "Bus & Metro pass",    "Transport",      800.0, now - oneDay * 3,  1);
    addTransaction(list, "High-speed Internet", "Utilities",      700.0, now - oneDay * 1,  1);
    addTransaction(list, "Movie tickets",       "Entertainment",  350.0, now - oneDay * 4,  0);
    addTransaction(list, "Doctor prescription", "Healthcare",    1200.0, now - oneDay * 10, 0);
    addTransaction(list, "Textbook purchase",   "Education",     1800.0, now - oneDay * 15, 0);
    addTransaction(list, "Restaurant dinner",   "Food",           650.0, now - oneDay * 6,  0);
    addTransaction(list, "Gym membership",      "Personal",       600.0, now - oneDay * 8,  1);
    addTransaction(list, "Online tech shopping","Shopping",      3200.0, now - oneDay * 12, 0);
    addTransaction(list, "Electricity bill",    "Utilities",      950.0, now - oneDay * 20, 1);
    addTransaction(list, "Coffee & breakfast",  "Food",           320.0, now - oneDay * 7,  0);
}

/* ── Load / Unload active user's workspace ────────────── */
static void loadUserWorkspace(const User *user) {
    g_app.currentUser = *user;
    g_app.isLoggedIn  = 1;
    setStorageUser(user->username);

    freeList(&g_app.txns);
    freeHistory(&g_app.history);

    initList(&g_app.txns);
    initHistory(&g_app.history);
    g_app.budgets.count    = 0;
    g_app.histFilterTxId   = 0;

    loadTransactions(&g_app.txns);
    loadBudgets(&g_app.budgets);
    loadHistory(&g_app.history);
    backfillHistory(&g_app.history, &g_app.txns);

    initCategories(g_app.categories, &g_app.catCount);
    collectCategories(&g_app.txns, g_app.categories, &g_app.catCount);

    int beforeRec = g_app.txns.count;
    applyRecurring(&g_app.txns);
    for (int i = beforeRec; i < g_app.txns.count; i++) {
        char details[MAX_DETAIL_LEN];
        snprintf(details, sizeof(details),
                 "Auto-generated recurring expense (Tk %.2f)",
                 g_app.txns.items[i].amount);
        recordHistory(&g_app.history, g_app.txns.items[i].id, "RECURRING",
                      &g_app.txns.items[i], details);
    }

    saveTransactions(&g_app.txns);
    saveHistory(&g_app.history);

    if (g_app.hFcCatCombo) {
        SendMessage(g_app.hFcCatCombo, CB_RESETCONTENT, 0, 0);
        for (int i = 0; i < g_app.catCount; i++)
            SendMessage(g_app.hFcCatCombo, CB_ADDSTRING, 0, (LPARAM)g_app.categories[i]);
        SendMessage(g_app.hFcCatCombo, CB_SETCURSEL, 0, 0);
    }
    if (g_app.hHistFilterEdit)
        SetWindowText(g_app.hHistFilterEdit, "");

    refreshList();
    refreshHistoryList();
    runForecastCalculation();

    char status[128];
    snprintf(status, sizeof(status), "Signed in as %s (@%s)",
             user->displayName, user->username);
    setStatus(status);

    if (g_app.hMain) {
        char winTitle[160];
        snprintf(winTitle, sizeof(winTitle),
                 "SmartSpend - Personal Finance Tracker (@%s)", user->username);
        SetWindowText(g_app.hMain, winTitle);
        InvalidateRect(g_app.hMain, NULL, TRUE);
    }
    if (g_app.hContent)
        InvalidateRect(g_app.hContent, NULL, TRUE);
}

/* ── Modal dialog helper ──────────────────────────────── */
static void showModal(HWND parent, WNDPROC proc, const char *title, int w, int h) {
    DWORD style   = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    DWORD exStyle = WS_EX_DLGMODALFRAME | WS_EX_TOPMOST;

    RECT wr = {0, 0, w, h};
    AdjustWindowRectEx(&wr, style, FALSE, exStyle);
    int winW = wr.right  - wr.left;
    int winH = wr.bottom - wr.top;

    int cx, cy;
    if (parent && IsWindowVisible(parent)) {
        RECT pr;
        GetWindowRect(parent, &pr);
        cx = pr.left + (pr.right  - pr.left - winW) / 2;
        cy = pr.top  + (pr.bottom - pr.top  - winH) / 2;
    } else {
        cx = (GetSystemMetrics(SM_CXSCREEN) - winW) / 2;
        cy = (GetSystemMetrics(SM_CYSCREEN) - winH) / 2;
    }

    HWND hDlg = CreateWindowEx(
        exStyle,
        CLS_DIALOG, title,
        style,
        cx, cy, winW, winH,
        parent, NULL, GetModuleHandle(NULL), NULL
    );
    SetWindowLongPtr(hDlg, GWLP_WNDPROC, (LONG_PTR)proc);
    SendMessage(hDlg, WM_CREATE, 0, 0);

    if (parent) EnableWindow(parent, FALSE);

    MSG msg;
    while (IsWindow(hDlg) && GetMessage(&msg, NULL, 0, 0)) {
        if (!IsDialogMessage(hDlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }
    if (parent) {
        EnableWindow(parent, TRUE);
        SetForegroundWindow(parent);
    }
}

/* ── SMTP Config Dialog ───────────────────────────────── */
static LRESULT CALLBACK SmtpConfigWndProc(HWND hwnd, UINT msg,
                                          WPARAM wParam, LPARAM lParam) {
    static HWND hHost, hPort, hSender, hPass;
    (void)lParam;

    switch (msg) {
    case WM_CREATE: {
        HINSTANCE hInst = GetModuleHandle(NULL);
        char host[128] = "smtp.gmail.com";
        char sender[MAX_EMAIL_LEN] = "";
        char pass[128] = "";
        int port = 587;
        loadSmtpConfig(host, sizeof(host), &port,
                       sender, sizeof(sender), pass, sizeof(pass));

        char portBuf[16];
        snprintf(portBuf, sizeof(portBuf), "%d", port > 0 ? port : 587);

        HWND hInfo = CreateWindowEx(0, "STATIC",
            "Optional: Configure SMTP (e.g. Gmail App Password) to send real verification emails.",
            WS_CHILD | WS_VISIBLE, 18, 12, 394, 30, hwnd, NULL, hInst, NULL);
        SendMessage(hInfo, WM_SETFONT, (WPARAM)g_app.hFontSmall, TRUE);

        int y = 52, lw = 120, ex = 144, ew = 266;

        HWND hL1 = CreateWindowEx(0, "STATIC", "SMTP Host:",
            WS_CHILD | WS_VISIBLE, 18, y + 3, lw, 20, hwnd, NULL, hInst, NULL);
        hHost = CreateWindowEx(WS_EX_CLIENTEDGE, "EDIT", host,
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
            ex, y, ew, 24, hwnd, (HMENU)SMTP_HOST, hInst, NULL);
        y += 36;

        HWND hL2 = CreateWindowEx(0, "STATIC", "SMTP Port:",
            WS_CHILD | WS_VISIBLE, 18, y + 3, lw, 20, hwnd, NULL, hInst, NULL);
        hPort = CreateWindowEx(WS_EX_CLIENTEDGE, "EDIT", portBuf,
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_NUMBER,
            ex, y, 90, 24, hwnd, (HMENU)SMTP_PORT, hInst, NULL);
        y += 36;

        HWND hL3 = CreateWindowEx(0, "STATIC", "Sender Email:",
            WS_CHILD | WS_VISIBLE, 18, y + 3, lw, 20, hwnd, NULL, hInst, NULL);
        hSender = CreateWindowEx(WS_EX_CLIENTEDGE, "EDIT", sender,
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
            ex, y, ew, 24, hwnd, (HMENU)SMTP_USER, hInst, NULL);
        y += 36;

        HWND hL4 = CreateWindowEx(0, "STATIC", "App Password:",
            WS_CHILD | WS_VISIBLE, 18, y + 3, lw, 20, hwnd, NULL, hInst, NULL);
        hPass = CreateWindowEx(WS_EX_CLIENTEDGE, "EDIT", pass,
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD,
            ex, y, ew, 24, hwnd, (HMENU)SMTP_PASS, hInst, NULL);
        y += 44;

        HWND hSave = CreateWindowEx(0, "BUTTON", "Save Settings",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
            ex, y, 130, 32, hwnd, (HMENU)SMTP_SAVE, hInst, NULL);
        HWND hCan = CreateWindowEx(0, "BUTTON", "Cancel",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            ex + 140, y, 80, 32, hwnd, (HMENU)SMTP_CANCEL, hInst, NULL);

        SendMessage(hL1,     WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hL2,     WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hL3,     WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hL4,     WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hHost,   WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hPort,   WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hSender, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hPass,   WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hSave,   WM_SETFONT, (WPARAM)g_app.hFontBold,    TRUE);
        SendMessage(hCan,    WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        SetFocus(hSender);
        return 0;
    }

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case SMTP_SAVE: {
            char host[128], portStr[16], sender[MAX_EMAIL_LEN], pass[128];
            GetWindowText(hHost,   host,    sizeof(host));
            GetWindowText(hPort,   portStr, sizeof(portStr));
            GetWindowText(hSender, sender,  sizeof(sender));
            GetWindowText(hPass,   pass,    sizeof(pass));
            int port = atoi(portStr);
            if (!saveSmtpConfig(host, port, sender, pass)) {
                MessageBox(hwnd, "Please fill in all SMTP fields with a valid port.",
                           "SMTP Setup", MB_OK | MB_ICONWARNING);
                return 0;
            }
            MessageBox(hwnd, "SMTP settings saved! Real verification emails are now enabled.",
                       "SMTP Setup", MB_OK | MB_ICONINFORMATION);
            DestroyWindow(hwnd);
            return 0;
        }
        case SMTP_CANCEL:
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

/* ── Built-in Verification Mail Outbox Viewer ──────────── */
static LRESULT CALLBACK OutboxWndProc(HWND hwnd, UINT msg,
                                      WPARAM wParam, LPARAM lParam) {
    static HWND hEdit;
    (void)lParam;

    switch (msg) {
    case WM_CREATE: {
        HINSTANCE hInst = GetModuleHandle(NULL);

        HWND hHdr = CreateWindowEx(0, "STATIC",
            "Verification emails saved locally (configure 'Mail Setup' to send via Gmail/SMTP):",
            WS_CHILD | WS_VISIBLE, 16, 12, 488, 20, hwnd, NULL, hInst, NULL);
        SendMessage(hHdr, WM_SETFONT, (WPARAM)g_app.hFontSmall, TRUE);

        hEdit = CreateWindowEx(WS_EX_CLIENTEDGE, "EDIT", "",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
            16, 38, 488, 246, hwnd, NULL, hInst, NULL);
        SendMessage(hEdit, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        /* Load mail_outbox.txt and convert LF -> CRLF for Win32 EDIT */
        FILE *f = fopen(getOutboxFile(), "r");
        if (f) {
            fseek(f, 0, SEEK_END);
            long sz = ftell(f);
            fseek(f, 0, SEEK_SET);
            if (sz > 0 && sz < 262144) {
                char *raw  = malloc((size_t)sz + 1);
                char *crlf = malloc((size_t)sz * 2 + 1);
                if (raw && crlf) {
                    size_t n = fread(raw, 1, (size_t)sz, f);
                    raw[n] = '\0';
                    size_t j = 0;
                    for (size_t i = 0; i < n; i++) {
                        if (raw[i] == '\n' && (i == 0 || raw[i - 1] != '\r'))
                            crlf[j++] = '\r';
                        crlf[j++] = raw[i];
                    }
                    crlf[j] = '\0';
                    SetWindowText(hEdit, crlf);
                    /* Scroll to bottom so newest verification mail is visible */
                    SendMessage(hEdit, EM_SETSEL, (WPARAM)j, (LPARAM)j);
                    SendMessage(hEdit, EM_SCROLLCARET, 0, 0);
                }
                free(raw);
                free(crlf);
            } else {
                SetWindowText(hEdit, "No verification emails in outbox yet.");
            }
            fclose(f);
        } else {
            SetWindowText(hEdit, "No verification emails in outbox yet.");
        }

        HWND hClose = CreateWindowEx(0, "BUTTON", "Close",
            WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
            414, 294, 90, 32, hwnd, (HMENU)DLG_CANCEL, hInst, NULL);
        SendMessage(hClose, WM_SETFONT, (WPARAM)g_app.hFontBold, TRUE);
        return 0;
    }

    case WM_COMMAND:
        if (LOWORD(wParam) == DLG_CANCEL || LOWORD(wParam) == DLG_OK) {
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

static void openOutboxViewer(HWND parent) {
    showModal(parent, OutboxWndProc, "SmartSpend - Verification Mail Outbox", 520, 338);
}

static LRESULT CALLBACK VerifyEmailWndProc(HWND hwnd, UINT msg,
                                           WPARAM wParam, LPARAM lParam) {
    static HWND hStatus, hCode, hErr;
    (void)lParam;

    switch (msg) {
    case WM_CREATE: {
        HINSTANCE hInst = GetModuleHandle(NULL);

        HWND hTitle = CreateWindowEx(0, "STATIC", "Verify Your Email Address",
            WS_CHILD | WS_VISIBLE, 20, 14, 400, 24, hwnd, NULL, hInst, NULL);
        SendMessage(hTitle, WM_SETFONT, (WPARAM)g_app.hFontTitle, TRUE);

        char targetBuf[160];
        snprintf(targetBuf, sizeof(targetBuf),
                 "Account: @%s   |   Email: %s",
                 g_verifyData.username, g_verifyData.email);
        HWND hTarget = CreateWindowEx(0, "STATIC", targetBuf,
            WS_CHILD | WS_VISIBLE, 20, 44, 400, 20, hwnd, NULL, hInst, NULL);
        SendMessage(hTarget, WM_SETFONT, (WPARAM)g_app.hFontBold, TRUE);

        char deliveryBuf[200];
        if (g_verifyData.sentViaSmtp) {
            snprintf(deliveryBuf, sizeof(deliveryBuf),
                     "A 6-digit verification code has been emailed to %s.",
                     g_verifyData.email);
        } else {
            snprintf(deliveryBuf, sizeof(deliveryBuf),
                     "Verification email saved to %s (click 'View Mail' to open).",
                     getOutboxFile());
        }
        hStatus = CreateWindowEx(0, "STATIC", deliveryBuf,
            WS_CHILD | WS_VISIBLE, 20, 70, 400, 32, hwnd, (HMENU)VERIFY_STATUS, hInst, NULL);
        SendMessage(hStatus, WM_SETFONT, (WPARAM)g_app.hFontSmall, TRUE);

        HWND hLC = CreateWindowEx(0, "STATIC", "6-Digit Code:",
            WS_CHILD | WS_VISIBLE, 20, 118, 120, 20, hwnd, NULL, hInst, NULL);
        hCode = CreateWindowEx(WS_EX_CLIENTEDGE, "EDIT", "",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_NUMBER,
            148, 115, 272, 26, hwnd, (HMENU)VERIFY_CODE, hInst, NULL);
        SendMessage(hLC,   WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hCode, WM_SETFONT, (WPARAM)g_app.hFontBold,    TRUE);

        hErr = CreateWindowEx(0, "STATIC", "",
            WS_CHILD | WS_VISIBLE, 20, 154, 400, 22, hwnd, (HMENU)VERIFY_ERR, hInst, NULL);
        SendMessage(hErr, WM_SETFONT, (WPARAM)g_app.hFontSmall, TRUE);

        HWND hVerify = CreateWindowEx(0, "BUTTON", "Verify Email",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
            20, 192, 110, 34, hwnd, (HMENU)VERIFY_OK, hInst, NULL);
        HWND hResend = CreateWindowEx(0, "BUTTON", "Resend Code",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            138, 192, 102, 34, hwnd, (HMENU)VERIFY_RESEND, hInst, NULL);
        HWND hOutbox = CreateWindowEx(0, "BUTTON", "View Mail",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            248, 192, 92, 34, hwnd, (HMENU)VERIFY_OUTBOX, hInst, NULL);
        HWND hBack = CreateWindowEx(0, "BUTTON", "Back",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            348, 192, 72, 34, hwnd, (HMENU)VERIFY_BACK, hInst, NULL);

        SendMessage(hVerify, WM_SETFONT, (WPARAM)g_app.hFontBold,    TRUE);
        SendMessage(hResend, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hOutbox, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hBack,   WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        SetFocus(hCode);
        return 0;
    }

    case WM_CTLCOLORSTATIC: {
        HDC hdcStatic = (HDC)wParam;
        HWND hCtl = (HWND)lParam;
        if (hCtl == hErr) {
            SetTextColor(hdcStatic, CLR_RED);
            SetBkMode(hdcStatic, TRANSPARENT);
            return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
        }
        if (hCtl == hStatus) {
            SetTextColor(hdcStatic, CLR_GREEN);
            SetBkMode(hdcStatic, TRANSPARENT);
            return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
        }
        break;
    }

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case VERIFY_OK: {
            char code[32], err[128];
            GetWindowText(hCode, code, sizeof(code));
            if (verifyUserEmail(g_verifyData.username, code,
                                &g_verifyData.user, err, sizeof(err))) {
                g_verifyData.verified = 1;
                DestroyWindow(hwnd);
            } else {
                SetWindowText(hErr, err);
            }
            return 0;
        }
        case VERIFY_RESEND: {
            int smtpOk = 0;
            char err[128], msgBuf[192];
            if (resendVerificationCode(g_verifyData.username, &smtpOk,
                                       err, sizeof(err))) {
                if (smtpOk) {
                    snprintf(msgBuf, sizeof(msgBuf),
                             "New verification code sent to %s via SMTP.",
                             g_verifyData.email);
                } else {
                    snprintf(msgBuf, sizeof(msgBuf),
                             "New verification code saved to %s.",
                             getOutboxFile());
                }
                SetWindowText(hStatus, msgBuf);
                SetWindowText(hErr, "");
            } else {
                SetWindowText(hErr, err);
            }
            return 0;
        }
        case VERIFY_OUTBOX:
            openOutboxViewer(hwnd);
            return 0;
        case VERIFY_BACK:
            g_verifyData.verified = 0;
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;

    case WM_CLOSE:
        g_verifyData.verified = 0;
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

/* ── Auth (Login & Registration) Dialog ───────────────── */
static void updateAuthModeUI(HWND hwnd, HWND hBtnLoginTab, HWND hBtnRegTab,
                             HWND hLblUser, HWND hLblName, HWND hName,
                             HWND hLblEmail, HWND hEmail,
                             HWND hLblPass, HWND hPass,
                             HWND hLblPass2, HWND hPass2,
                             HWND hMailBtn, HWND hSubmit, HWND hExit,
                             HWND hErr) {
    int reg = g_authData.isRegisterMode;
    ShowWindow(hLblName,  reg ? SW_SHOW : SW_HIDE);
    ShowWindow(hName,     reg ? SW_SHOW : SW_HIDE);
    ShowWindow(hLblEmail, reg ? SW_SHOW : SW_HIDE);
    ShowWindow(hEmail,    reg ? SW_SHOW : SW_HIDE);
    ShowWindow(hLblPass2, reg ? SW_SHOW : SW_HIDE);
    ShowWindow(hPass2,    reg ? SW_SHOW : SW_HIDE);

    SetWindowText(hLblUser, reg ? "Username:" : "Username / Email:");

    int lw = 128, ex = 156, ew = 250;
    if (reg) {
        SetWindowPos(hLblPass, NULL, 20, 223, lw, 20, SWP_NOZORDER);
        SetWindowPos(hPass,    NULL, ex, 220, ew, 24, SWP_NOZORDER);
        SetWindowPos(hErr,     NULL, 20, 292, 386, 22, SWP_NOZORDER);
        SetWindowPos(hMailBtn, NULL, 20, 326, 98, 34, SWP_NOZORDER);
        SetWindowPos(hSubmit,  NULL, 180, 326, 136, 34, SWP_NOZORDER);
        SetWindowPos(hExit,    NULL, 326, 326, 80, 34, SWP_NOZORDER);
    } else {
        SetWindowPos(hLblPass, NULL, 20, 151, lw, 20, SWP_NOZORDER);
        SetWindowPos(hPass,    NULL, ex, 148, ew, 24, SWP_NOZORDER);
        SetWindowPos(hErr,     NULL, 20, 188, 386, 22, SWP_NOZORDER);
        SetWindowPos(hMailBtn, NULL, 20, 222, 98, 34, SWP_NOZORDER);
        SetWindowPos(hSubmit,  NULL, 180, 222, 136, 34, SWP_NOZORDER);
        SetWindowPos(hExit,    NULL, 326, 222, 80, 34, SWP_NOZORDER);
    }

    SetWindowText(hSubmit, reg ? "Create Account" : "Sign In");
    SetWindowText(hwnd, reg ? "SmartSpend - Register Account"
                            : "SmartSpend - Sign In");
    SetWindowText(hBtnLoginTab, reg ? "Login" : "[ Login ]");
    SetWindowText(hBtnRegTab,   reg ? "[ Register ]" : "Register");
    SetWindowText(hErr, "");
}

static LRESULT CALLBACK AuthWndProc(HWND hwnd, UINT msg,
                                    WPARAM wParam, LPARAM lParam) {
    static HWND hBtnLoginTab, hBtnRegTab;
    static HWND hLblUser, hUser, hLblName, hName, hLblEmail, hEmail;
    static HWND hLblPass, hPass, hLblPass2, hPass2;
    static HWND hErr, hMailBtn, hSubmit, hExit;
    (void)lParam;

    switch (msg) {
    case WM_CREATE: {
        HINSTANCE hInst = GetModuleHandle(NULL);

        HWND hTitle = CreateWindowEx(0, "STATIC", "SmartSpend Account Access",
            WS_CHILD | WS_VISIBLE, 20, 14, 386, 26, hwnd, NULL, hInst, NULL);
        SendMessage(hTitle, WM_SETFONT, (WPARAM)g_app.hFontTitle, TRUE);

        HWND hSub = CreateWindowEx(0, "STATIC",
            "Sign in or register with email verification to continue.",
            WS_CHILD | WS_VISIBLE, 20, 40, 386, 18, hwnd, NULL, hInst, NULL);
        SendMessage(hSub, WM_SETFONT, (WPARAM)g_app.hFontSmall, TRUE);

        hBtnLoginTab = CreateWindowEx(0, "BUTTON", "[ Login ]",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            20, 66, 188, 30, hwnd, (HMENU)AUTH_TAB_LOGIN, hInst, NULL);
        hBtnRegTab = CreateWindowEx(0, "BUTTON", "Register",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            218, 66, 188, 30, hwnd, (HMENU)AUTH_TAB_REG, hInst, NULL);
        SendMessage(hBtnLoginTab, WM_SETFONT, (WPARAM)g_app.hFontBold, TRUE);
        SendMessage(hBtnRegTab,   WM_SETFONT, (WPARAM)g_app.hFontBold, TRUE);

        int lw = 128, ex = 156, ew = 250;

        hLblUser = CreateWindowEx(0, "STATIC", "Username:",
            WS_CHILD | WS_VISIBLE, 20, 115, lw, 20, hwnd, (HMENU)AUTH_LBL_USER, hInst, NULL);
        hUser = CreateWindowEx(WS_EX_CLIENTEDGE, "EDIT", "",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
            ex, 112, ew, 24, hwnd, (HMENU)AUTH_USER, hInst, NULL);
        SendMessage(hLblUser, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hUser,    WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        hLblName = CreateWindowEx(0, "STATIC", "Display Name:",
            WS_CHILD | WS_VISIBLE, 20, 151, lw, 20, hwnd, (HMENU)AUTH_LBL_NAME, hInst, NULL);
        hName = CreateWindowEx(WS_EX_CLIENTEDGE, "EDIT", "",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
            ex, 148, ew, 24, hwnd, (HMENU)AUTH_NAME, hInst, NULL);
        SendMessage(hLblName, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hName,    WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        hLblEmail = CreateWindowEx(0, "STATIC", "Email Address:",
            WS_CHILD | WS_VISIBLE, 20, 187, lw, 20, hwnd, (HMENU)AUTH_LBL_EMAIL, hInst, NULL);
        hEmail = CreateWindowEx(WS_EX_CLIENTEDGE, "EDIT", "",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
            ex, 184, ew, 24, hwnd, (HMENU)AUTH_EMAIL, hInst, NULL);
        SendMessage(hLblEmail, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hEmail,    WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        hLblPass = CreateWindowEx(0, "STATIC", "Password:",
            WS_CHILD | WS_VISIBLE, 20, 223, lw, 20, hwnd, (HMENU)AUTH_LBL_PASS, hInst, NULL);
        hPass = CreateWindowEx(WS_EX_CLIENTEDGE, "EDIT", "",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD,
            ex, 220, ew, 24, hwnd, (HMENU)AUTH_PASS, hInst, NULL);
        SendMessage(hLblPass, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hPass,    WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        hLblPass2 = CreateWindowEx(0, "STATIC", "Confirm Password:",
            WS_CHILD | WS_VISIBLE, 20, 259, lw, 20, hwnd, (HMENU)AUTH_LBL_PASS2, hInst, NULL);
        hPass2 = CreateWindowEx(WS_EX_CLIENTEDGE, "EDIT", "",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD,
            ex, 256, ew, 24, hwnd, (HMENU)AUTH_PASS2, hInst, NULL);
        SendMessage(hLblPass2, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hPass2,    WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        hErr = CreateWindowEx(0, "STATIC", "",
            WS_CHILD | WS_VISIBLE, 20, 292, 386, 22, hwnd, (HMENU)AUTH_ERR, hInst, NULL);
        SendMessage(hErr, WM_SETFONT, (WPARAM)g_app.hFontSmall, TRUE);

        hMailBtn = CreateWindowEx(0, "BUTTON", "Mail Setup",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            20, 326, 98, 34, hwnd, (HMENU)AUTH_SMTP_BTN, hInst, NULL);
        hSubmit = CreateWindowEx(0, "BUTTON", "Sign In",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
            180, 326, 136, 34, hwnd, (HMENU)AUTH_SUBMIT, hInst, NULL);
        hExit = CreateWindowEx(0, "BUTTON", "Exit",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            326, 326, 80, 34, hwnd, (HMENU)AUTH_EXIT, hInst, NULL);
        SendMessage(hMailBtn, WM_SETFONT, (WPARAM)g_app.hFontSmall,   TRUE);
        SendMessage(hSubmit,  WM_SETFONT, (WPARAM)g_app.hFontBold,    TRUE);
        SendMessage(hExit,    WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        /* Default to Register tab if no accounts exist yet */
        g_authData.isRegisterMode = (countUsers() == 0) ? 1 : 0;
        updateAuthModeUI(hwnd, hBtnLoginTab, hBtnRegTab,
                         hLblUser, hLblName, hName, hLblEmail, hEmail,
                         hLblPass, hPass, hLblPass2, hPass2,
                         hMailBtn, hSubmit, hExit, hErr);
        SetFocus(hUser);
        return 0;
    }

    case WM_CTLCOLORSTATIC: {
        HDC hdcStatic = (HDC)wParam;
        HWND hCtl = (HWND)lParam;
        if (hCtl == hErr) {
            SetTextColor(hdcStatic, CLR_RED);
            SetBkMode(hdcStatic, TRANSPARENT);
            return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
        }
        break;
    }

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case AUTH_TAB_LOGIN:
            g_authData.isRegisterMode = 0;
            updateAuthModeUI(hwnd, hBtnLoginTab, hBtnRegTab,
                             hLblUser, hLblName, hName, hLblEmail, hEmail,
                             hLblPass, hPass, hLblPass2, hPass2,
                             hMailBtn, hSubmit, hExit, hErr);
            SetFocus(hUser);
            return 0;

        case AUTH_TAB_REG:
            g_authData.isRegisterMode = 1;
            updateAuthModeUI(hwnd, hBtnLoginTab, hBtnRegTab,
                             hLblUser, hLblName, hName, hLblEmail, hEmail,
                             hLblPass, hPass, hLblPass2, hPass2,
                             hMailBtn, hSubmit, hExit, hErr);
            SetFocus(hUser);
            return 0;

        case AUTH_SMTP_BTN:
            showModal(hwnd, SmtpConfigWndProc, "SMTP Mail Setup", 430, 250);
            return 0;

        case AUTH_SUBMIT: {
            char username[MAX_EMAIL_LEN], name[MAX_NAME_LEN];
            char email[MAX_EMAIL_LEN], pass[64], pass2[64], err[128];

            GetWindowText(hUser,  username, sizeof(username));
            GetWindowText(hName,  name,     sizeof(name));
            GetWindowText(hEmail, email,    sizeof(email));
            GetWindowText(hPass,  pass,     sizeof(pass));
            GetWindowText(hPass2, pass2,    sizeof(pass2));

            if (g_authData.isRegisterMode) {
                if (strcmp(pass, pass2) != 0) {
                    SetWindowText(hErr, "Passwords do not match.");
                    return 0;
                }
                int sentSmtp = 0;
                if (registerUser(username, name, email, pass,
                                 &sentSmtp, err, sizeof(err))) {
                    memset(&g_verifyData, 0, sizeof(g_verifyData));
                    strncpy(g_verifyData.username, username, MAX_USERNAME_LEN - 1);
                    strncpy(g_verifyData.email,    email,    MAX_EMAIL_LEN - 1);
                    g_verifyData.sentViaSmtp = sentSmtp;

                    showModal(hwnd, VerifyEmailWndProc,
                              "SmartSpend - Email Verification", 440, 248);
                    if (g_verifyData.verified) {
                        g_authData.user          = g_verifyData.user;
                        g_authData.authenticated = 1;
                        DestroyWindow(hwnd);
                    } else {
                        SetWindowText(hErr, "Account pending verification. Sign in to verify.");
                    }
                } else {
                    SetWindowText(hErr, err);
                }
            } else {
                int st = loginUser(username, pass, &g_authData.user, err, sizeof(err));
                if (st == 1) {
                    g_authData.authenticated = 1;
                    DestroyWindow(hwnd);
                } else if (st == -1) {
                    memset(&g_verifyData, 0, sizeof(g_verifyData));
                    strncpy(g_verifyData.username, g_authData.user.username, MAX_USERNAME_LEN - 1);
                    strncpy(g_verifyData.email,    g_authData.user.email,    MAX_EMAIL_LEN - 1);
                    g_verifyData.sentViaSmtp = 0;

                    showModal(hwnd, VerifyEmailWndProc,
                              "SmartSpend - Email Verification", 440, 248);
                    if (g_verifyData.verified) {
                        g_authData.user          = g_verifyData.user;
                        g_authData.authenticated = 1;
                        DestroyWindow(hwnd);
                    } else {
                        SetWindowText(hErr, err);
                    }
                } else {
                    SetWindowText(hErr, err);
                }
            }
            return 0;
        }

        case AUTH_EXIT:
            g_authData.authenticated = 0;
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;

    case WM_CLOSE:
        g_authData.authenticated = 0;
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

/* ── Add / Edit Transaction dialog ────────────────────── */
static LRESULT CALLBACK AddTransWndProc(HWND hwnd, UINT msg,
                                        WPARAM wParam, LPARAM lParam) {
    static HWND hDesc, hAmt, hCat, hDate, hRecur;
    (void)lParam;

    switch (msg) {
    case WM_CREATE: {
        HINSTANCE hInst = GetModuleHandle(NULL);
        int y = 20, lw = 130, ex = 150, ew = 210;

        HWND hL1 = CreateWindowEx(0,"STATIC","Description:",
                       WS_CHILD|WS_VISIBLE,18,y,lw,20,hwnd,NULL,hInst,NULL);
        hDesc = CreateWindowEx(WS_EX_CLIENTEDGE,"EDIT",
                       g_addData.editMode ? g_addData.description : "",
                       WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,
                       ex,y,ew,24,hwnd,(HMENU)DLG_DESC,hInst,NULL);
        y += 36;

        HWND hL2 = CreateWindowEx(0,"STATIC","Category:",
                       WS_CHILD|WS_VISIBLE,18,y,lw,20,hwnd,NULL,hInst,NULL);
        hCat = CreateWindowEx(0,"COMBOBOX","",
                       WS_CHILD|WS_VISIBLE|WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,
                       ex,y,ew,200,hwnd,(HMENU)DLG_CATEGORY,hInst,NULL);
        int selIdx = 0;
        for (int i = 0; i < g_app.catCount; i++) {
            SendMessage(hCat, CB_ADDSTRING, 0, (LPARAM)g_app.categories[i]);
            if (g_addData.editMode && strcmp(g_app.categories[i], g_addData.category) == 0)
                selIdx = i;
        }
        SendMessage(hCat, CB_SETCURSEL, selIdx, 0);
        y += 36;

        HWND hL3 = CreateWindowEx(0,"STATIC","Amount (Tk):",
                       WS_CHILD|WS_VISIBLE,18,y,lw,20,hwnd,NULL,hInst,NULL);
        char amtInit[32] = "";
        if (g_addData.editMode)
            snprintf(amtInit, sizeof(amtInit), "%.2f", g_addData.amount);
        hAmt = CreateWindowEx(WS_EX_CLIENTEDGE,"EDIT",amtInit,
                       WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,
                       ex,y,ew,24,hwnd,(HMENU)DLG_AMOUNT,hInst,NULL);
        y += 36;

        HWND hL4 = CreateWindowEx(0,"STATIC","Date (DD/MM/YYYY):",
                       WS_CHILD|WS_VISIBLE,18,y,lw,20,hwnd,NULL,hInst,NULL);
        char dateInit[16];
        formatDate(g_addData.editMode ? g_addData.date : time(NULL),
                   dateInit, sizeof(dateInit));
        hDate = CreateWindowEx(WS_EX_CLIENTEDGE,"EDIT",dateInit,
                       WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,
                       ex,y,ew,24,hwnd,(HMENU)DLG_DATE,hInst,NULL);
        y += 36;

        hRecur = CreateWindowEx(0,"BUTTON","Recurring bill (repeats monthly)",
                       WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_AUTOCHECKBOX,
                       ex,y,ew,22,hwnd,(HMENU)DLG_RECURRING,hInst,NULL);
        if (g_addData.editMode && g_addData.isRecurring)
            SendMessage(hRecur, BM_SETCHECK, BST_CHECKED, 0);
        y += 42;

        HWND hBtnOk = CreateWindowEx(0,"BUTTON",
                       g_addData.editMode ? "Save Changes" : "Add Transaction",
                       WS_CHILD|WS_VISIBLE|BS_DEFPUSHBUTTON,
                       ex,y,130,32,hwnd,(HMENU)DLG_OK,hInst,NULL);
        HWND hBtnCc = CreateWindowEx(0,"BUTTON","Cancel",
                       WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,
                       ex+140,y,70,32,hwnd,(HMENU)DLG_CANCEL,hInst,NULL);

        SendMessage(hL1, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hL2, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hL3, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hL4, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hDesc, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hCat, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hAmt, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hDate, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hRecur, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hBtnOk, WM_SETFONT, (WPARAM)g_app.hFontBold, TRUE);
        SendMessage(hBtnCc, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        SetFocus(hDesc);
        return 0;
    }

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case DLG_OK: {
            char descBuf[MAX_DESC_LEN], amtBuf[32], dateBuf[16];
            GetWindowText(hDesc, descBuf, MAX_DESC_LEN);
            GetWindowText(hAmt,  amtBuf,  sizeof(amtBuf));
            GetWindowText(hDate, dateBuf, sizeof(dateBuf));

            if (descBuf[0] == '\0') {
                MessageBox(hwnd, "Please enter an expense description.", "Missing Information",
                           MB_OK | MB_ICONWARNING);
                return 0;
            }
            double amount = atof(amtBuf);
            if (amount <= 0.0) {
                MessageBox(hwnd, "Please enter a valid positive amount.", "Invalid Amount",
                           MB_OK | MB_ICONWARNING);
                return 0;
            }

            strncpy(g_addData.description, descBuf, MAX_DESC_LEN - 1);
            g_addData.description[MAX_DESC_LEN - 1] = '\0';
            g_addData.amount = amount;

            int sel = (int)SendMessage(hCat, CB_GETCURSEL, 0, 0);
            if (sel >= 0 && sel < g_app.catCount)
                strncpy(g_addData.category, g_app.categories[sel], MAX_CAT_LEN - 1);
            else
                strncpy(g_addData.category, "Other", MAX_CAT_LEN - 1);
            g_addData.category[MAX_CAT_LEN - 1] = '\0';

            int d = 1, m = 1, y = 2026;
            if (sscanf(dateBuf, "%d/%d/%d", &d, &m, &y) == 3) {
                struct tm t2 = {0};
                t2.tm_mday = d; t2.tm_mon = m - 1; t2.tm_year = y - 1900;
                g_addData.date = mktime(&t2);
            } else if (!g_addData.editMode) {
                g_addData.date = time(NULL);
            }
            g_addData.isRecurring =
                (SendMessage(hRecur, BM_GETCHECK, 0, 0) == BST_CHECKED) ? 1 : 0;
            g_addData.confirmed = 1;
            DestroyWindow(hwnd);
            return 0;
        }
        case DLG_CANCEL:
            g_addData.confirmed = 0;
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;

    case WM_CLOSE:
        g_addData.confirmed = 0;
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

/* ── Per-Entry History Modal Dialog ───────────────────── */
static LRESULT CALLBACK EntryHistWndProc(HWND hwnd, UINT msg,
                                         WPARAM wParam, LPARAM lParam) {
    static HWND hLV;
    (void)lParam;

    switch (msg) {
    case WM_CREATE: {
        HINSTANCE hInst = GetModuleHandle(NULL);

        HWND hHdrLbl = CreateWindowEx(0, "STATIC", g_entryHistData.title,
            WS_CHILD | WS_VISIBLE, 16, 12, 650, 22, hwnd, NULL, hInst, NULL);
        SendMessage(hHdrLbl, WM_SETFONT, (WPARAM)g_app.hFontBold, TRUE);

        hLV = CreateWindowEx(WS_EX_CLIENTEDGE, WC_LISTVIEW, "",
            WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS | WS_BORDER,
            16, 42, 650, 270, hwnd, (HMENU)DLG_HIST_LV, hInst, NULL);
        ListView_SetExtendedListViewStyle(hLV, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
        SendMessage(hLV, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        LVCOLUMN lvc = {0};
        lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        struct { const char *name; int w; } cols[] = {
            {"Timestamp", 145}, {"Action", 85}, {"Amount", 95},
            {"Category", 105}, {"Change Details", 215}
        };
        for (int i = 0; i < 5; i++) {
            lvc.iSubItem = i;
            lvc.pszText  = (LPSTR)cols[i].name;
            lvc.cx       = cols[i].w;
            ListView_InsertColumn(hLV, i, &lvc);
        }

        HistoryEntry items[64];
        int n = getEntryHistory(&g_app.history, g_entryHistData.txId, items, 64);
        for (int i = 0; i < n; i++) {
            char dtBuf[24], amtBuf[32];
            formatDateTime(items[i].timestamp, dtBuf, sizeof(dtBuf));
            snprintf(amtBuf, sizeof(amtBuf), "Tk %.2f", items[i].amount);

            LVITEM lvi = {0};
            lvi.mask    = LVIF_TEXT;
            lvi.iItem   = i;
            lvi.pszText = dtBuf;
            int row = ListView_InsertItem(hLV, &lvi);
            ListView_SetItemText(hLV, row, 1, (LPSTR)items[i].action);
            ListView_SetItemText(hLV, row, 2, amtBuf);
            ListView_SetItemText(hLV, row, 3, (LPSTR)items[i].category);
            ListView_SetItemText(hLV, row, 4, (LPSTR)items[i].details);
        }

        HWND hCloseBtn = CreateWindowEx(0, "BUTTON", "Close",
            WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
            576, 322, 90, 30, hwnd, (HMENU)DLG_CANCEL, hInst, NULL);
        SendMessage(hCloseBtn, WM_SETFONT, (WPARAM)g_app.hFontBold, TRUE);
        return 0;
    }

    case WM_COMMAND:
        if (LOWORD(wParam) == DLG_CANCEL || LOWORD(wParam) == DLG_OK) {
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

/* ── Set Budget dialog ────────────────────────────────── */
static LRESULT CALLBACK SetBudgetWndProc(HWND hwnd, UINT msg,
                                         WPARAM wParam, LPARAM lParam) {
    static HWND hCat, hLimit;
    (void)lParam;

    switch (msg) {
    case WM_CREATE: {
        HINSTANCE hInst = GetModuleHandle(NULL);
        int y = 20, lw = 130, ex = 150, ew = 190;

        HWND hL1 = CreateWindowEx(0,"STATIC","Select Category:",
                       WS_CHILD|WS_VISIBLE,18,y,lw,20,hwnd,NULL,hInst,NULL);
        hCat = CreateWindowEx(0,"COMBOBOX","",
                       WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST|WS_VSCROLL,
                       ex,y,ew,200,hwnd,(HMENU)DLG_CATCOMBO,hInst,NULL);
        for (int i = 0; i < g_app.catCount; i++)
            SendMessage(hCat, CB_ADDSTRING, 0, (LPARAM)g_app.categories[i]);
        SendMessage(hCat, CB_SETCURSEL, 0, 0);
        y += 40;

        HWND hL2 = CreateWindowEx(0,"STATIC","Monthly Limit (Tk):",
                       WS_CHILD|WS_VISIBLE,18,y,lw,20,hwnd,NULL,hInst,NULL);
        hLimit = CreateWindowEx(WS_EX_CLIENTEDGE,"EDIT","",
                       WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,
                       ex,y,ew,24,hwnd,(HMENU)DLG_AMOUNT,hInst,NULL);
        y += 46;

        HWND hBtnOk = CreateWindowEx(0,"BUTTON","Save Budget",
                       WS_CHILD|WS_VISIBLE|BS_DEFPUSHBUTTON,
                       ex,y,110,32,hwnd,(HMENU)DLG_OK,hInst,NULL);
        HWND hBtnCc = CreateWindowEx(0,"BUTTON","Cancel",
                       WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,
                       ex+116,y,70,32,hwnd,(HMENU)DLG_CANCEL,hInst,NULL);

        SendMessage(hL1, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hL2, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hCat, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hLimit, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);
        SendMessage(hBtnOk, WM_SETFONT, (WPARAM)g_app.hFontBold, TRUE);
        SendMessage(hBtnCc, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        SetFocus(hLimit);
        return 0;
    }

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case DLG_OK: {
            char limBuf[32];
            GetWindowText(hLimit, limBuf, sizeof(limBuf));
            double limit = atof(limBuf);
            if (limit <= 0.0) {
                MessageBox(hwnd, "Please enter a valid monthly spending limit.", "Invalid Limit",
                           MB_OK | MB_ICONWARNING);
                return 0;
            }
            int sel = (int)SendMessage(hCat, CB_GETCURSEL, 0, 0);
            if (sel >= 0 && sel < g_app.catCount)
                strncpy(g_budgetData.category, g_app.categories[sel], MAX_CAT_LEN - 1);
            else
                strncpy(g_budgetData.category, "Other", MAX_CAT_LEN - 1);
            g_budgetData.category[MAX_CAT_LEN - 1] = '\0';
            g_budgetData.limit     = limit;
            g_budgetData.confirmed = 1;
            DestroyWindow(hwnd);
            return 0;
        }
        case DLG_CANCEL:
            g_budgetData.confirmed = 0;
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;

    case WM_CLOSE:
        g_budgetData.confirmed = 0;
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

/* ── Open Entry History Modal for selected transaction ── */
static void openSelectedEntryHistory(HWND hwnd) {
    int sel = ListView_GetNextItem(g_app.hList, -1, LVNI_SELECTED);
    if (sel < 0) {
        MessageBox(hwnd, "Please select a transaction entry to inspect its history.",
                   "Entry History", MB_OK | MB_ICONINFORMATION);
        return;
    }
    LVITEM lvi = {0};
    lvi.mask  = LVIF_PARAM;
    lvi.iItem = sel;
    ListView_GetItem(g_app.hList, &lvi);
    int txId = (int)lvi.lParam;

    Transaction *t = findTransaction(&g_app.txns, txId);
    g_entryHistData.txId = txId;
    if (t) {
        snprintf(g_entryHistData.title, sizeof(g_entryHistData.title),
                 "Entry #%d History - %s (%s, Tk %.2f)",
                 txId, t->description, t->category, t->amount);
    } else {
        snprintf(g_entryHistData.title, sizeof(g_entryHistData.title),
                 "Entry #%d History", txId);
    }
    showModal(hwnd, EntryHistWndProc, "Transaction Entry History", 682, 372);
}

/* ── Content Window Procedure ─────────────────────────── */
static LRESULT CALLBACK ContentWndProc(HWND hwnd, UINT msg,
                                       WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1; /* Double-buffering in WM_PAINT */

    case WM_SIZE: {
        int cw = LOWORD(lParam), ch = HIWORD(lParam);

        /* Top right action buttons */
        SetWindowPos(g_app.hBtnAdd,       NULL, cw - 426, 14, 90,  32, SWP_NOZORDER);
        SetWindowPos(g_app.hBtnEdit,      NULL, cw - 330, 14, 96,  32, SWP_NOZORDER);
        SetWindowPos(g_app.hBtnViewHist,  NULL, cw - 228, 14, 102, 32, SWP_NOZORDER);
        SetWindowPos(g_app.hBtnDel,       NULL, cw - 120, 14, 100, 32, SWP_NOZORDER);

        SetWindowPos(g_app.hBtnSetBudget, NULL, cw - 160, 14, 140, 32, SWP_NOZORDER);

        /* History filter controls in header */
        SetWindowPos(g_app.hHistFilterEdit, NULL, cw - 266, 17, 70, 26, SWP_NOZORDER);
        SetWindowPos(g_app.hHistFilterBtn,  NULL, cw - 190, 14, 82, 32, SWP_NOZORDER);
        SetWindowPos(g_app.hHistAllBtn,     NULL, cw - 102, 14, 82, 32, SWP_NOZORDER);

        /* ListViews */
        SetWindowPos(g_app.hList,     NULL, 20, HEADER_H + 14, cw - 40, ch - HEADER_H - 28, SWP_NOZORDER);
        SetWindowPos(g_app.hHistList, NULL, 20, HEADER_H + 14, cw - 40, ch - HEADER_H - 28, SWP_NOZORDER);

        /* Interactive controls for Forecast page */
        int fcTop = HEADER_H + 215;
        SetWindowPos(g_app.hFcCatCombo, NULL, 40, fcTop + 36, 180, 200, SWP_NOZORDER);
        SetWindowPos(g_app.hFcBtn10,    NULL, 230, fcTop + 34, 46, 28, SWP_NOZORDER);
        SetWindowPos(g_app.hFcBtn20,    NULL, 282, fcTop + 34, 46, 28, SWP_NOZORDER);
        SetWindowPos(g_app.hFcBtn30,    NULL, 334, fcTop + 34, 46, 28, SWP_NOZORDER);
        SetWindowPos(g_app.hFcBtn50,    NULL, 386, fcTop + 34, 46, 28, SWP_NOZORDER);
        SetWindowPos(g_app.hFcCutEdit,  NULL, 442, fcTop + 36, 48, 25, SWP_NOZORDER);
        SetWindowPos(g_app.hFcCalcBtn,  NULL, 510, fcTop + 33, 140, 30, SWP_NOZORDER);

        /* Export page buttons */
        int cardW = (cw - 60) / 2;
        SetWindowPos(g_app.hBtnExportCSV, NULL, 36, HEADER_H + 180, cardW - 32, 38, SWP_NOZORDER);
        SetWindowPos(g_app.hBtnExportRpt, NULL, 36 + cardW + 20, HEADER_H + 180, cardW - 32, 38, SWP_NOZORDER);

        return 0;
    }

    case WM_NOTIFY: {
        NMHDR *nm = (NMHDR *)lParam;
        if (nm && nm->idFrom == IDC_LIST_TRANS && nm->code == NM_DBLCLK) {
            openSelectedEntryHistory(g_app.hMain);
            return 0;
        }
        break;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdcReal = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);

        HDC hdc = CreateCompatibleDC(hdcReal);
        HBITMAP hMemBmp = CreateCompatibleBitmap(hdcReal, rc.right, rc.bottom);
        HBITMAP hOldBmp = (HBITMAP)SelectObject(hdc, hMemBmp);

        HBRUSH hBg = CreateSolidBrush(CLR_BG);
        FillRect(hdc, &rc, hBg);
        DeleteObject(hBg);

        int pg = g_app.currentPage;
        static const char *titles[PAGE_COUNT] = {
            "Dashboard", "Transactions Registry", "Entry Change History",
            "Budget Enforcer", "Analytics & Insights",
            "Forecast & Savings Simulator", "Exports & Reports"
        };
        static const char *subtitles[PAGE_COUNT] = {
            "Real-time overview of your finances and monthly spending trends",
            "Add, edit, delete, or double-click any entry to view its history",
            "Complete audit log of creation, edits, recurring bills, and deletions",
            "Monitor spending limits and keep your budget in check",
            "Deep breakdown of spending behavior and category distribution",
            "Predict upcoming month expenses and calculate lifestyle savings",
            "Export data to CSV spreadsheets and comprehensive plaintext reports"
        };

        /* Top Header Strip */
        RECT headerRect = {rc.left, rc.top, rc.right, rc.top + HEADER_H};
        HBRUSH hHdrBg = CreateSolidBrush(CLR_WHITE);
        FillRect(hdc, &headerRect, hHdrBg);
        DeleteObject(hHdrBg);

        HPEN hSep = CreatePen(PS_SOLID, 1, CLR_BORDER);
        SelectObject(hdc, hSep);
        MoveToEx(hdc, rc.left, rc.top + HEADER_H, NULL);
        LineTo(hdc, rc.right, rc.top + HEADER_H);
        DeleteObject(hSep);

        SetBkMode(hdc, TRANSPARENT);
        SelectObject(hdc, g_app.hFontHeading);
        SetTextColor(hdc, CLR_TEXT_DARK);
        TextOut(hdc, 24, 10, titles[pg], (int)strlen(titles[pg]));

        SelectObject(hdc, g_app.hFontSmall);
        SetTextColor(hdc, CLR_TEXT_MUTED);
        TextOut(hdc, 25, 36, subtitles[pg], (int)strlen(subtitles[pg]));

        if (pg == PAGE_HISTORY) {
            SelectObject(hdc, g_app.hFontSmall);
            SetTextColor(hdc, CLR_TEXT_MUTED);
            TextOut(hdc, rc.right - 332, 22, "Entry ID:", 9);
        }

        RECT content = {rc.left + 20, rc.top + HEADER_H + 14, rc.right - 20, rc.bottom - 14};

        switch (pg) {
        case PAGE_DASHBOARD: {
            int cx = content.left;
            int cy = content.top;
            int cardW = (content.right - content.left - 24) / 3;
            int cardH = 92;
            char valBuf[64];

            snprintf(valBuf, sizeof(valBuf), "Tk %.2f", spentThisMonth(&g_app.txns));
            drawCard(hdc, cx, cy, cardW, cardH,
                     "SPENT THIS MONTH", valBuf, "Current calendar month", CLR_ACCENT);

            snprintf(valBuf, sizeof(valBuf), "Tk %.2f", forecastNextMonth(&g_app.txns));
            drawCard(hdc, cx + cardW + 12, cy, cardW, cardH,
                     "NEXT MONTH FORECAST", valBuf, "Predicted via linear regression", CLR_ORANGE);

            drawCard(hdc, cx + 2 * (cardW + 12), cy, cardW, cardH,
                     "TOP SPENDING CATEGORY", topCategory(&g_app.txns), "Highest expenditure source", CLR_GREEN);

            /* Monthly Spending Chart Card */
            int chartY = cy + cardH + 16;
            int chartH = 220;
            drawRoundRect(hdc, cx, chartY, content.right - content.left, chartH,
                          CARD_R, CLR_CARD, CLR_BORDER);

            time_t now2 = time(NULL);
            struct tm *tmNow = localtime(&now2);
            int curYear = tmNow ? (tmNow->tm_year + 1900) : 2026;
            double totals[12];
            monthlyTotals(&g_app.txns, totals, curYear);

            static const char *months[12] = {
                "Jan","Feb","Mar","Apr","May","Jun",
                "Jul","Aug","Sep","Oct","Nov","Dec"
            };
            char chartTitle[64];
            snprintf(chartTitle, sizeof(chartTitle), "Monthly Expenditure Trends (%d)", curYear);
            RECT cInner = {cx + 12, chartY + 6, content.right - 12, chartY + chartH - 8};
            drawBarChart(hdc, cInner, totals, months, 12, chartTitle);

            /* Recent Transactions Card Table */
            int listY = chartY + chartH + 16;
            int listH = content.bottom - listY;
            if (listH > 60) {
                drawRoundRect(hdc, cx, listY, content.right - content.left, listH,
                              CARD_R, CLR_CARD, CLR_BORDER);

                SelectObject(hdc, g_app.hFontTitle);
                SetTextColor(hdc, CLR_TEXT_DARK);
                TextOut(hdc, cx + 16, listY + 12, "Recent Activity Log", 19);

                int thY = listY + 38;
                HBRUSH hThBg = CreateSolidBrush(RGB(248, 250, 252));
                RECT thRect = {cx + 14, thY, content.right - 14, thY + 24};
                FillRect(hdc, &thRect, hThBg);
                DeleteObject(hThBg);

                SelectObject(hdc, g_app.hFontBold);
                SetTextColor(hdc, CLR_TEXT_MUTED);
                TextOut(hdc, cx + 24,  thY + 4, "Date", 4);
                TextOut(hdc, cx + 130, thY + 4, "Description", 11);
                TextOut(hdc, cx + 380, thY + 4, "Category", 8);
                TextOut(hdc, cx + 520, thY + 4, "Amount", 6);
                TextOut(hdc, cx + 640, thY + 4, "Type", 4);

                int rowY = thY + 28;
                SelectObject(hdc, g_app.hFontRegular);
                int shown = 0;
                for (int i = g_app.txns.count - 1; i >= 0 && rowY < listY + listH - 24 && shown < 5; i--, shown++) {
                    const Transaction *tr = &g_app.txns.items[i];
                    char dBuf[16], amtBuf[32];
                    formatDate(tr->date, dBuf, sizeof(dBuf));
                    snprintf(amtBuf, sizeof(amtBuf), "Tk %.2f", tr->amount);

                    HPEN hRowPen = CreatePen(PS_SOLID, 1, RGB(241, 245, 249));
                    SelectObject(hdc, hRowPen);
                    MoveToEx(hdc, cx + 14, rowY, NULL);
                    LineTo(hdc, content.right - 14, rowY);
                    DeleteObject(hRowPen);

                    SetTextColor(hdc, CLR_TEXT_MUTED);
                    TextOut(hdc, cx + 24, rowY + 4, dBuf, (int)strlen(dBuf));

                    SetTextColor(hdc, CLR_TEXT_DARK);
                    TextOut(hdc, cx + 130, rowY + 4, tr->description, (int)strlen(tr->description));

                    SetTextColor(hdc, CLR_ACCENT);
                    TextOut(hdc, cx + 380, rowY + 4, tr->category, (int)strlen(tr->category));

                    SetTextColor(hdc, CLR_TEXT_DARK);
                    SelectObject(hdc, g_app.hFontBold);
                    TextOut(hdc, cx + 520, rowY + 4, amtBuf, (int)strlen(amtBuf));
                    SelectObject(hdc, g_app.hFontRegular);

                    if (tr->isRecurring) {
                        SetTextColor(hdc, CLR_GREEN);
                        TextOut(hdc, cx + 640, rowY + 4, "Recurring (Auto)", 16);
                    } else {
                        SetTextColor(hdc, CLR_TEXT_MUTED);
                        TextOut(hdc, cx + 640, rowY + 4, "Standard", 8);
                    }
                    rowY += 28;
                }
                if (g_app.txns.count == 0) {
                    SetTextColor(hdc, CLR_TEXT_MUTED);
                    TextOut(hdc, cx + 24, rowY + 8,
                            "No transactions yet. Go to Transactions -> '+ Add' to record your first expense.", 80);
                }
            }
            break;
        }

        case PAGE_TRANSACTIONS:
        case PAGE_HISTORY:
            /* Managed via native ListView controls */
            break;

        case PAGE_BUDGET: {
            if (g_app.budgets.count == 0) {
                drawRoundRect(hdc, content.left, content.top, content.right - content.left, 160,
                              CARD_R, CLR_CARD, CLR_BORDER);
                SelectObject(hdc, g_app.hFontTitle);
                SetTextColor(hdc, CLR_TEXT_DARK);
                TextOut(hdc, content.left + 24, content.top + 24, "No Active Budgets Defined", 25);
                SelectObject(hdc, g_app.hFontRegular);
                SetTextColor(hdc, CLR_TEXT_MUTED);
                TextOut(hdc, content.left + 24, content.top + 52,
                        "Setting monthly spending targets helps keep your personal expenses within boundaries.", 86);
                TextOut(hdc, content.left + 24, content.top + 76,
                        "Click the '+ Set Budget' button in the top right to assign your first category limit.", 86);
            } else {
                drawBudgetBars(hdc, content, &g_app.txns, &g_app.budgets);
            }
            break;
        }

        case PAGE_INSIGHTS: {
            int cx = content.left, cy = content.top;
            int nStats = 4;
            int cardW = (content.right - content.left - (nStats - 1) * 12) / nStats;
            int cardH = 90;
            char b1[64], b2[64], b3[64], b4[64];

            snprintf(b1, sizeof(b1), "Tk %.2f", totalSpent(&g_app.txns));
            drawCard(hdc, cx, cy, cardW, cardH, "ALL-TIME SPENT", b1, "Total tracked expenditure", CLR_ACCENT);

            snprintf(b2, sizeof(b2), "Tk %.2f", spentThisMonth(&g_app.txns));
            drawCard(hdc, cx + cardW + 12, cy, cardW, cardH, "THIS MONTH", b2, "Current monthly total", CLR_ORANGE);

            double avgVal = (g_app.txns.count > 0) ? (totalSpent(&g_app.txns) / g_app.txns.count) : 0.0;
            snprintf(b3, sizeof(b3), "Tk %.2f", avgVal);
            drawCard(hdc, cx + 2*(cardW + 12), cy, cardW, cardH, "AVG TRANSACTION", b3, "Mean per-expense amount", CLR_GREEN);

            snprintf(b4, sizeof(b4), "%d entries", g_app.txns.count);
            drawCard(hdc, cx + 3*(cardW + 12), cy, cardW, cardH, "TRANSACTIONS", b4, "Total recorded transactions", RGB(14, 165, 233));

            int chartY = cy + cardH + 16;
            int chartH = 240;
            drawRoundRect(hdc, cx, chartY, content.right - content.left, chartH,
                          CARD_R, CLR_CARD, CLR_BORDER);

            if (g_app.catCount > 0) {
                double catTotals[MAX_CATEGORIES] = {0.0};
                const char *catLabels[MAX_CATEGORIES];
                for (int i = 0; i < g_app.catCount; i++) {
                    catTotals[i] = spentByCategory(&g_app.txns, g_app.categories[i]);
                    catLabels[i] = g_app.categories[i];
                }
                RECT cInner = {cx + 12, chartY + 6, content.right - 12, chartY + chartH - 8};
                drawBarChart(hdc, cInner, catTotals, catLabels, g_app.catCount, "Expenditure by Category (All Time)");
            }
            break;
        }

        case PAGE_FORECAST: {
            int cx = content.left, cy = content.top;

            double nextMonthFc   = forecastNextMonth(&g_app.txns);
            double qtrOutlook    = nextMonthFc * 3.0;
            double annualRunRate = nextMonthFc * 12.0;

            int nCards = 3;
            int cardW = (content.right - content.left - (nCards - 1) * 12) / nCards;
            int cardH = 92;
            char f1[64], f2[64], f3[64];

            snprintf(f1, sizeof(f1), "Tk %.2f", nextMonthFc);
            drawCard(hdc, cx, cy, cardW, cardH,
                     "PROJECTED NEXT MONTH", f1, "Based on 6-month linear regression", CLR_ORANGE);

            snprintf(f2, sizeof(f2), "Tk %.2f", qtrOutlook);
            drawCard(hdc, cx + cardW + 12, cy, cardW, cardH,
                     "QUARTERLY OUTLOOK (3 MO)", f2, "Estimated 90-day cash outflow", CLR_ACCENT);

            snprintf(f3, sizeof(f3), "Tk %.2f", annualRunRate);
            drawCard(hdc, cx + 2*(cardW + 12), cy, cardW, cardH,
                     "ANNUAL RUN-RATE", f3, "Projected 12-month expenditure", RGB(14, 165, 233));

            int simY = cy + cardH + 16;
            int simH = 150;
            drawRoundRect(hdc, cx, simY, content.right - content.left, simH,
                          CARD_R, CLR_CARD, CLR_BORDER);

            SelectObject(hdc, g_app.hFontTitle);
            SetTextColor(hdc, CLR_TEXT_DARK);
            TextOut(hdc, cx + 20, simY + 12, "Interactive \"What-If\" Lifestyle Savings Simulator", 50);

            SelectObject(hdc, g_app.hFontSmall);
            SetTextColor(hdc, CLR_TEXT_MUTED);
            TextOut(hdc, cx + 20, simY + 34,
                    "Select a spending category and test percentage cuts to see immediate monthly & annual savings:", 95);

            SelectObject(hdc, g_app.hFontBold);
            SetTextColor(hdc, CLR_TEXT_DARK);
            TextOut(hdc, cx + 20, simY + 58, "1. Category:", 12);
            TextOut(hdc, cx + 210, simY + 58, "2. Spending Cut (%):", 20);

            int resX = cx + (content.right - content.left) - 340;
            int resW = 320;
            int resH = 110;
            int resY = simY + 24;

            drawRoundRect(hdc, resX, resY, resW, resH, 8, CLR_GREEN_LIGHT, RGB(187, 247, 208));

            SelectObject(hdc, g_app.hFontSmall);
            SetTextColor(hdc, RGB(22, 101, 52));
            char scenarioHeader[128];
            snprintf(scenarioHeader, sizeof(scenarioHeader), "Scenario: Cut %s by %.0f%%",
                     g_app.fcSelectedCat[0] ? g_app.fcSelectedCat : "Food",
                     g_app.fcCutPercent > 0 ? g_app.fcCutPercent : 20.0);
            TextOut(hdc, resX + 16, resY + 12, scenarioHeader, (int)strlen(scenarioHeader));

            char annBuf[64], moBuf[64];
            snprintf(annBuf, sizeof(annBuf), "+ Tk %.2f / year", g_app.fcAnnualSavings);
            snprintf(moBuf, sizeof(moBuf), "Saves ~ Tk %.2f every month", g_app.fcMonthlySavings);

            SelectObject(hdc, g_app.hFontHeading);
            SetTextColor(hdc, CLR_GREEN);
            TextOut(hdc, resX + 16, resY + 32, annBuf, (int)strlen(annBuf));

            SelectObject(hdc, g_app.hFontBold);
            SetTextColor(hdc, RGB(21, 128, 61));
            TextOut(hdc, resX + 16, resY + 66, moBuf, (int)strlen(moBuf));

            SelectObject(hdc, g_app.hFontSmall);
            SetTextColor(hdc, CLR_TEXT_MUTED);
            TextOut(hdc, resX + 16, resY + 86, "Pure cash retained in your pocket!", 34);

            int recY = simY + simH + 16;
            int recH = content.bottom - recY;
            if (recH > 60) {
                drawRoundRect(hdc, cx, recY, content.right - content.left, recH,
                              CARD_R, CLR_CARD, CLR_BORDER);

                SelectObject(hdc, g_app.hFontTitle);
                SetTextColor(hdc, CLR_TEXT_DARK);
                TextOut(hdc, cx + 20, recY + 12, "Fixed Monthly Recurring Commitments", 36);

                SelectObject(hdc, g_app.hFontSmall);
                SetTextColor(hdc, CLR_TEXT_MUTED);
                TextOut(hdc, cx + 20, recY + 34,
                        "These expenses repeat automatically every month and represent your baseline budget floor.", 90);

                int rY = recY + 58;
                double recurringTotal = 0.0;
                SelectObject(hdc, g_app.hFontRegular);
                for (int i = 0; i < g_app.txns.count && rY < recY + recH - 24; i++) {
                    if (g_app.txns.items[i].isRecurring) {
                        const Transaction *rt = &g_app.txns.items[i];
                        recurringTotal += rt->amount;

                        char line[256];
                        snprintf(line, sizeof(line), "- %-26s [%-12s]   Tk %.2f / month",
                                 rt->description, rt->category, rt->amount);

                        SetTextColor(hdc, CLR_TEXT_DARK);
                        TextOut(hdc, cx + 24, rY, line, (int)strlen(line));
                        rY += 24;
                    }
                }

                if (recurringTotal > 0.0) {
                    char totBuf[128];
                    snprintf(totBuf, sizeof(totBuf), "Total Fixed Commitments: Tk %.2f / month (Tk %.2f / year)",
                             recurringTotal, recurringTotal * 12.0);
                    SelectObject(hdc, g_app.hFontBold);
                    SetTextColor(hdc, CLR_ACCENT);
                    TextOut(hdc, cx + 24, rY + 4, totBuf, (int)strlen(totBuf));
                }
            }
            break;
        }

        case PAGE_EXPORT: {
            int cx = content.left, cy = content.top + 10;
            int cardW = (content.right - content.left - 24) / 2;
            int cardH = 260;

            drawRoundRect(hdc, cx, cy, cardW, cardH, CARD_R, CLR_CARD, CLR_BORDER);
            SelectObject(hdc, g_app.hFontHeading);
            SetTextColor(hdc, CLR_TEXT_DARK);
            TextOut(hdc, cx + 24, cy + 24, "Export to CSV Spreadsheet", 25);

            SelectObject(hdc, g_app.hFontRegular);
            SetTextColor(hdc, CLR_TEXT_MUTED);
            TextOut(hdc, cx + 24, cy + 58, "Exports all recorded transactions into a clean CSV format", 57);
            TextOut(hdc, cx + 24, cy + 80, "compatible with Microsoft Excel, Google Sheets, or Numbers.", 58);

            SelectObject(hdc, g_app.hFontBold);
            SetTextColor(hdc, CLR_ACCENT);
            TextOut(hdc, cx + 24, cy + 120, "Output Destination: exports/transactions.csv", 44);

            int rx = cx + cardW + 24;
            drawRoundRect(hdc, rx, cy, cardW, cardH, CARD_R, CLR_CARD, CLR_BORDER);
            SelectObject(hdc, g_app.hFontHeading);
            SetTextColor(hdc, CLR_TEXT_DARK);
            TextOut(hdc, rx + 24, cy + 24, "Generate Audit Report", 21);

            SelectObject(hdc, g_app.hFontRegular);
            SetTextColor(hdc, CLR_TEXT_MUTED);
            TextOut(hdc, rx + 24, cy + 58, "Generates a comprehensive financial statement including", 55);
            TextOut(hdc, rx + 24, cy + 80, "all-time totals, monthly forecasts, budget limits, and history.", 63);

            SelectObject(hdc, g_app.hFontBold);
            SetTextColor(hdc, CLR_ACCENT);
            TextOut(hdc, rx + 24, cy + 120, "Output Destination: exports/report.txt", 37);
            break;
        }

        default:
            break;
        }

        BitBlt(hdcReal, 0, 0, rc.right, rc.bottom, hdc, 0, 0, SRCCOPY);

        SelectObject(hdc, hOldBmp);
        DeleteObject(hMemBmp);
        DeleteDC(hdc);

        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_COMMAND:
        SendMessage(g_app.hMain, WM_COMMAND, wParam, lParam);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

/* ── Main Window Procedure ────────────────────────────── */
static void createNavButton(HINSTANCE hInst, int idx, const char *label, int x, int y) {
    g_app.hNavBtns[idx] = CreateWindowEx(
        0, "BUTTON", label,
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        x, y, SIDEBAR_W - 24, NAV_BTN_H,
        g_app.hMain, (HMENU)(UINT_PTR)(IDC_NAV_FIRST + idx),
        hInst, NULL
    );
}

static LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg,
                                    WPARAM wParam, LPARAM lParam) {
    static HBRUSH hSidebarBrush = NULL;
    HINSTANCE hInst = (HINSTANCE)GetWindowLongPtr(hwnd, GWLP_HINSTANCE);

    switch (msg) {

    case WM_CREATE: {
        hSidebarBrush = CreateSolidBrush(CLR_SIDEBAR);
        g_app.hMain   = hwnd;

        /* Navigation Buttons */
        static const char *navLabels[PAGE_COUNT] = {
            "  Dashboard",
            "  Transactions",
            "  Entry History",
            "  Budget Tracker",
            "  Insights & Trends",
            "  Forecast & Simulator",
            "  Export Data"
        };
        for (int i = 0; i < PAGE_COUNT; i++)
            createNavButton(hInst, i, navLabels[i], 12, HEADER_H + 14 + i * (NAV_BTN_H + 5));

        /* Logout Button in Sidebar Bottom */
        g_app.hBtnLogout = CreateWindowEx(
            0, "BUTTON", "Logout / Switch User",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            14, 0, SIDEBAR_W - 28, 30,
            hwnd, (HMENU)IDC_BTN_LOGOUT, hInst, NULL
        );
        SendMessage(g_app.hBtnLogout, WM_SETFONT, (WPARAM)g_app.hFontSmall, TRUE);

        /* Content Window */
        RECT cr;
        GetClientRect(hwnd, &cr);
        int cw = cr.right - cr.left - SIDEBAR_W;
        int ch = cr.bottom - cr.top - STATUS_H;
        g_app.hContent = CreateWindowEx(
            0, CLS_CONTENT, "",
            WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
            SIDEBAR_W, 0, cw, ch,
            hwnd, NULL, hInst, NULL
        );

        /* Status Bar */
        g_app.hStatus = CreateWindowEx(
            0, STATUSCLASSNAME, "Ready",
            WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
            0, 0, 0, 0, hwnd, (HMENU)IDOK, hInst, NULL
        );
        SendMessage(g_app.hStatus, WM_SETFONT, (WPARAM)g_app.hFontSmall, TRUE);

        /* Transaction ListView */
        g_app.hList = CreateWindowEx(
            WS_EX_CLIENTEDGE, WC_LISTVIEW, "",
            WS_CHILD | LVS_REPORT | LVS_SHOWSELALWAYS | WS_BORDER,
            20, HEADER_H + 14, cw - 40, ch - HEADER_H - 28,
            g_app.hContent, (HMENU)IDC_LIST_TRANS, hInst, NULL
        );
        ListView_SetExtendedListViewStyle(g_app.hList,
            LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
        SendMessage(g_app.hList, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        HWND hHdr = ListView_GetHeader(g_app.hList);
        if (hHdr) SendMessage(hHdr, WM_SETFONT, (WPARAM)g_app.hFontBold, TRUE);

        LVCOLUMN lvc = {0};
        lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        struct { const char *name; int w; } cols[] = {
            {"ID", 60}, {"Date", 105}, {"Description", 250}, {"Category", 130},
            {"Amount (Tk)", 115}, {"Recurring", 110}
        };
        for (int i = 0; i < 6; i++) {
            lvc.iSubItem = i;
            lvc.pszText  = (LPSTR)cols[i].name;
            lvc.cx       = cols[i].w;
            ListView_InsertColumn(g_app.hList, i, &lvc);
        }

        /* History ListView */
        g_app.hHistList = CreateWindowEx(
            WS_EX_CLIENTEDGE, WC_LISTVIEW, "",
            WS_CHILD | LVS_REPORT | LVS_SHOWSELALWAYS | WS_BORDER,
            20, HEADER_H + 14, cw - 40, ch - HEADER_H - 28,
            g_app.hContent, (HMENU)IDC_LIST_HISTORY, hInst, NULL
        );
        ListView_SetExtendedListViewStyle(g_app.hHistList,
            LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
        SendMessage(g_app.hHistList, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        HWND hHistHdr = ListView_GetHeader(g_app.hHistList);
        if (hHistHdr) SendMessage(hHistHdr, WM_SETFONT, (WPARAM)g_app.hFontBold, TRUE);

        struct { const char *name; int w; } hCols[] = {
            {"Entry ID", 70}, {"Timestamp", 145}, {"Action", 90},
            {"Description", 170}, {"Category", 105}, {"Amount", 100},
            {"Change Details", 230}
        };
        for (int i = 0; i < 7; i++) {
            lvc.iSubItem = i;
            lvc.pszText  = (LPSTR)hCols[i].name;
            lvc.cx       = hCols[i].w;
            ListView_InsertColumn(g_app.hHistList, i, &lvc);
        }

        /* Transactions Top Action Buttons */
        g_app.hBtnAdd = CreateWindowEx(0,"BUTTON","+ Add",
            WS_CHILD|BS_PUSHBUTTON, 0,0,90,32,
            g_app.hContent,(HMENU)IDC_BTN_ADD,hInst,NULL);
        SendMessage(g_app.hBtnAdd, WM_SETFONT, (WPARAM)g_app.hFontBold, TRUE);

        g_app.hBtnEdit = CreateWindowEx(0,"BUTTON","Edit Selected",
            WS_CHILD|BS_PUSHBUTTON, 0,0,96,32,
            g_app.hContent,(HMENU)IDC_BTN_EDIT,hInst,NULL);
        SendMessage(g_app.hBtnEdit, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        g_app.hBtnViewHist = CreateWindowEx(0,"BUTTON","Entry History",
            WS_CHILD|BS_PUSHBUTTON, 0,0,102,32,
            g_app.hContent,(HMENU)IDC_BTN_VIEW_HIST,hInst,NULL);
        SendMessage(g_app.hBtnViewHist, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        g_app.hBtnDel = CreateWindowEx(0,"BUTTON","Delete",
            WS_CHILD|BS_PUSHBUTTON, 0,0,100,32,
            g_app.hContent,(HMENU)IDC_BTN_DELETE,hInst,NULL);
        SendMessage(g_app.hBtnDel, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        /* History Filter Controls */
        g_app.hHistFilterEdit = CreateWindowEx(WS_EX_CLIENTEDGE,"EDIT","",
            WS_CHILD|ES_AUTOHSCROLL|ES_NUMBER, 0,0,70,26,
            g_app.hContent,(HMENU)IDC_EDIT_HIST_FILTER,hInst,NULL);
        SendMessage(g_app.hHistFilterEdit, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        g_app.hHistFilterBtn = CreateWindowEx(0,"BUTTON","Filter ID",
            WS_CHILD|BS_PUSHBUTTON, 0,0,82,32,
            g_app.hContent,(HMENU)IDC_BTN_HIST_FILTER,hInst,NULL);
        SendMessage(g_app.hHistFilterBtn, WM_SETFONT, (WPARAM)g_app.hFontBold, TRUE);

        g_app.hHistAllBtn = CreateWindowEx(0,"BUTTON","Show All",
            WS_CHILD|BS_PUSHBUTTON, 0,0,82,32,
            g_app.hContent,(HMENU)IDC_BTN_HIST_ALL,hInst,NULL);
        SendMessage(g_app.hHistAllBtn, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        /* Budget Button */
        g_app.hBtnSetBudget = CreateWindowEx(0,"BUTTON","+ Set Budget",
            WS_CHILD|BS_PUSHBUTTON, 0,0,140,32,
            g_app.hContent,(HMENU)IDC_BTN_SETBUDGET,hInst,NULL);
        SendMessage(g_app.hBtnSetBudget, WM_SETFONT, (WPARAM)g_app.hFontBold, TRUE);

        /* Interactive Forecast & Simulator Controls */
        g_app.hFcCatCombo = CreateWindowEx(0,"COMBOBOX","",
            WS_CHILD|CBS_DROPDOWNLIST|WS_VSCROLL, 0,0,180,200,
            g_app.hContent,(HMENU)IDC_COMBO_FC_CAT,hInst,NULL);
        SendMessage(g_app.hFcCatCombo, WM_SETFONT, (WPARAM)g_app.hFontRegular, TRUE);

        g_app.hFcBtn10 = CreateWindowEx(0,"BUTTON","10%",
            WS_CHILD|BS_PUSHBUTTON, 0,0,46,28,
            g_app.hContent,(HMENU)IDC_BTN_FC_10,hInst,NULL);
        SendMessage(g_app.hFcBtn10, WM_SETFONT, (WPARAM)g_app.hFontSmall, TRUE);

        g_app.hFcBtn20 = CreateWindowEx(0,"BUTTON","20%",
            WS_CHILD|BS_PUSHBUTTON, 0,0,46,28,
            g_app.hContent,(HMENU)IDC_BTN_FC_20,hInst,NULL);
        SendMessage(g_app.hFcBtn20, WM_SETFONT, (WPARAM)g_app.hFontSmall, TRUE);

        g_app.hFcBtn30 = CreateWindowEx(0,"BUTTON","30%",
            WS_CHILD|BS_PUSHBUTTON, 0,0,46,28,
            g_app.hContent,(HMENU)IDC_BTN_FC_30,hInst,NULL);
        SendMessage(g_app.hFcBtn30, WM_SETFONT, (WPARAM)g_app.hFontSmall, TRUE);

        g_app.hFcBtn50 = CreateWindowEx(0,"BUTTON","50%",
            WS_CHILD|BS_PUSHBUTTON, 0,0,46,28,
            g_app.hContent,(HMENU)IDC_BTN_FC_50,hInst,NULL);
        SendMessage(g_app.hFcBtn50, WM_SETFONT, (WPARAM)g_app.hFontSmall, TRUE);

        g_app.hFcCutEdit = CreateWindowEx(WS_EX_CLIENTEDGE,"EDIT","20",
            WS_CHILD|ES_AUTOHSCROLL|ES_NUMBER, 0,0,48,25,
            g_app.hContent,(HMENU)IDC_EDIT_FC_CUT,hInst,NULL);
        SendMessage(g_app.hFcCutEdit, WM_SETFONT, (WPARAM)g_app.hFontBold, TRUE);

        g_app.hFcCalcBtn = CreateWindowEx(0,"BUTTON","Calculate Savings",
            WS_CHILD|BS_DEFPUSHBUTTON, 0,0,140,30,
            g_app.hContent,(HMENU)IDC_BTN_FC_CALC,hInst,NULL);
        SendMessage(g_app.hFcCalcBtn, WM_SETFONT, (WPARAM)g_app.hFontBold, TRUE);

        /* Export Page Buttons */
        g_app.hBtnExportCSV = CreateWindowEx(0,"BUTTON","Export to CSV Spreadsheet",
            WS_CHILD|BS_PUSHBUTTON, 0,0,240,38,
            g_app.hContent,(HMENU)IDC_BTN_EXPORTCSV,hInst,NULL);
        SendMessage(g_app.hBtnExportCSV, WM_SETFONT, (WPARAM)g_app.hFontBold, TRUE);

        g_app.hBtnExportRpt = CreateWindowEx(0,"BUTTON","Generate Full Audit Report",
            WS_CHILD|BS_PUSHBUTTON, 0,0,240,38,
            g_app.hContent,(HMENU)IDC_BTN_EXPORTRPT,hInst,NULL);
        SendMessage(g_app.hBtnExportRpt, WM_SETFONT, (WPARAM)g_app.hFontBold, TRUE);

        RECT contentRect;
        GetClientRect(g_app.hContent, &contentRect);
        SendMessage(g_app.hContent, WM_SIZE, 0,
                    MAKELPARAM(contentRect.right, contentRect.bottom));

        g_app.currentPage = PAGE_DASHBOARD;
        updatePageLayout();
        return 0;
    }

    case WM_SIZE: {
        int W = LOWORD(lParam), H = HIWORD(lParam);
        int contentW = W - SIDEBAR_W;
        int contentH = H - STATUS_H;
        if (contentW < 1) contentW = 1;
        if (contentH < 1) contentH = 1;

        SetWindowPos(g_app.hContent, NULL,
                     SIDEBAR_W, 0, contentW, contentH, SWP_NOZORDER);
        SendMessage(g_app.hStatus, WM_SIZE, 0, 0);

        for (int i = 0; i < PAGE_COUNT; i++) {
            SetWindowPos(g_app.hNavBtns[i], NULL,
                         12, HEADER_H + 14 + i * (NAV_BTN_H + 5),
                         SIDEBAR_W - 24, NAV_BTN_H, SWP_NOZORDER);
        }
        SetWindowPos(g_app.hBtnLogout, NULL,
                     14, H - STATUS_H - 42, SIDEBAR_W - 28, 30, SWP_NOZORDER);
        return 0;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);

        RECT sideRect = {0, 0, SIDEBAR_W, rc.bottom};
        FillRect(hdc, &sideRect, hSidebarBrush);

        SetBkMode(hdc, TRANSPARENT);
        SelectObject(hdc, g_app.hFontHeading);
        SetTextColor(hdc, CLR_WHITE);
        TextOut(hdc, 20, 14, "SmartSpend", 10);

        SelectObject(hdc, g_app.hFontSmall);
        SetTextColor(hdc, RGB(148, 163, 184));
        TextOut(hdc, 20, 38, "Personal Finance Tracker", 24);

        HPEN hPen = CreatePen(PS_SOLID, 1, RGB(30, 41, 59));
        SelectObject(hdc, hPen);
        MoveToEx(hdc, 12, HEADER_H, NULL);
        LineTo(hdc, SIDEBAR_W - 12, HEADER_H);
        DeleteObject(hPen);

        /* Signed-in User Badge above Logout button */
        if (g_app.isLoggedIn) {
            int badgeY = rc.bottom - STATUS_H - 96;
            drawRoundRect(hdc, 12, badgeY, SIDEBAR_W - 24, 46, 6,
                          RGB(30, 41, 59), RGB(51, 65, 85));
            SelectObject(hdc, g_app.hFontBold);
            SetTextColor(hdc, CLR_WHITE);
            TextOut(hdc, 22, badgeY + 7, g_app.currentUser.displayName,
                    (int)strlen(g_app.currentUser.displayName));

            char userTag[40];
            snprintf(userTag, sizeof(userTag), "@%s", g_app.currentUser.username);
            SelectObject(hdc, g_app.hFontSmall);
            SetTextColor(hdc, RGB(148, 163, 184));
            TextOut(hdc, 22, badgeY + 25, userTag, (int)strlen(userTag));
        }

        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *dis = (DRAWITEMSTRUCT *)lParam;
        int idx = (int)(dis->CtlID - IDC_NAV_FIRST);
        if (idx < 0 || idx >= PAGE_COUNT) break;

        int isActive = (idx == g_app.currentPage);
        int isPressed = (dis->itemState & ODS_SELECTED) != 0;
        int isHot = (dis->itemState & ODS_HOTLIGHT) != 0;
        COLORREF bgColor = isPressed ? CLR_ACCENT_HOV
                         : (isActive ? CLR_ACCENT
                             : (isHot ? CLR_SIDEBAR_HOV : CLR_SIDEBAR));

        HBRUSH hBr = CreateSolidBrush(bgColor);
        FillRect(dis->hDC, &dis->rcItem, hBr);
        DeleteObject(hBr);

        if (isActive) {
            HBRUSH hLine = CreateSolidBrush(CLR_WHITE);
            RECT lineR = {dis->rcItem.left, dis->rcItem.top + 4,
                          dis->rcItem.left + 4, dis->rcItem.bottom - 4};
            FillRect(dis->hDC, &lineR, hLine);
            DeleteObject(hLine);
        }

        char btnText[64];
        GetWindowText(dis->hwndItem, btnText, sizeof(btnText));
        SetBkMode(dis->hDC, TRANSPARENT);
        HFONT hOldFont = (HFONT)SelectObject(dis->hDC, isActive ? g_app.hFontBold : g_app.hFontRegular);
        SetTextColor(dis->hDC, isActive || isPressed ? CLR_WHITE : RGB(148, 163, 184));
        RECT textRect = dis->rcItem;
        textRect.left += 14;
        DrawText(dis->hDC, btnText, -1, &textRect,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        SelectObject(dis->hDC, hOldFont);
        return TRUE;
    }

    case WM_COMMAND: {
        int id = LOWORD(wParam);

        /* Navigation Buttons */
        if (id >= IDC_NAV_FIRST && id < IDC_NAV_FIRST + PAGE_COUNT) {
            g_app.currentPage = id - IDC_NAV_FIRST;
            updatePageLayout();
            for (int i = 0; i < PAGE_COUNT; i++) {
                InvalidateRect(g_app.hNavBtns[i], NULL, TRUE);
                UpdateWindow(g_app.hNavBtns[i]);
            }
            return 0;
        }

        /* Interactive Forecast Quick Percentage Buttons */
        if (id == IDC_BTN_FC_10) { SetWindowText(g_app.hFcCutEdit, "10"); runForecastCalculation(); return 0; }
        if (id == IDC_BTN_FC_20) { SetWindowText(g_app.hFcCutEdit, "20"); runForecastCalculation(); return 0; }
        if (id == IDC_BTN_FC_30) { SetWindowText(g_app.hFcCutEdit, "30"); runForecastCalculation(); return 0; }
        if (id == IDC_BTN_FC_50) { SetWindowText(g_app.hFcCutEdit, "50"); runForecastCalculation(); return 0; }
        if (id == IDC_BTN_FC_CALC) { runForecastCalculation(); return 0; }
        if (id == IDC_COMBO_FC_CAT && HIWORD(wParam) == CBN_SELCHANGE) { runForecastCalculation(); return 0; }

        /* History Filter Controls */
        if (id == IDC_BTN_HIST_FILTER) {
            char buf[32];
            GetWindowText(g_app.hHistFilterEdit, buf, sizeof(buf));
            g_app.histFilterTxId = atoi(buf);
            refreshHistoryList();
            return 0;
        }
        if (id == IDC_BTN_HIST_ALL) {
            g_app.histFilterTxId = 0;
            SetWindowText(g_app.hHistFilterEdit, "");
            refreshHistoryList();
            return 0;
        }

        switch (id) {
        case IDC_BTN_ADD: {
            memset(&g_addData, 0, sizeof(g_addData));
            g_addData.editMode = 0;
            showModal(hwnd, AddTransWndProc, "Add New Transaction", 385, 260);
            if (g_addData.confirmed) {
                if (addTransaction(&g_app.txns,
                                   g_addData.description,
                                   g_addData.category,
                                   g_addData.amount,
                                   g_addData.date,
                                   g_addData.isRecurring)) {
                    Transaction *added = &g_app.txns.items[g_app.txns.count - 1];
                    char details[MAX_DETAIL_LEN];
                    snprintf(details, sizeof(details),
                             "Created entry: Tk %.2f in %s",
                             added->amount, added->category);
                    recordHistory(&g_app.history, added->id, "CREATED", added, details);
                    collectCategories(&g_app.txns, g_app.categories, &g_app.catCount);
                    saveTransactions(&g_app.txns);
                    saveHistory(&g_app.history);
                    refreshList();
                    refreshHistoryList();
                    runForecastCalculation();
                    setStatus("Transaction added and recorded in history.");
                    InvalidateRect(g_app.hContent, NULL, TRUE);
                }
            }
            return 0;
        }

        case IDC_BTN_EDIT: {
            int sel = ListView_GetNextItem(g_app.hList, -1, LVNI_SELECTED);
            if (sel < 0) {
                MessageBox(hwnd, "Please select a transaction to edit.", "Edit Transaction",
                           MB_OK | MB_ICONINFORMATION);
                return 0;
            }
            LVITEM lvi = {0};
            lvi.mask  = LVIF_PARAM;
            lvi.iItem = sel;
            ListView_GetItem(g_app.hList, &lvi);
            int txId = (int)lvi.lParam;

            Transaction *t = findTransaction(&g_app.txns, txId);
            if (!t) return 0;

            Transaction before = *t;
            memset(&g_addData, 0, sizeof(g_addData));
            g_addData.editMode    = 1;
            g_addData.txId        = txId;
            g_addData.amount      = t->amount;
            g_addData.date        = t->date;
            g_addData.isRecurring = t->isRecurring;
            strncpy(g_addData.description, t->description, MAX_DESC_LEN - 1);
            strncpy(g_addData.category,    t->category,    MAX_CAT_LEN - 1);

            showModal(hwnd, AddTransWndProc, "Edit Transaction", 385, 260);
            if (g_addData.confirmed) {
                updateTransaction(&g_app.txns, txId,
                                  g_addData.description,
                                  g_addData.category,
                                  g_addData.amount,
                                  g_addData.date,
                                  g_addData.isRecurring);
                Transaction *after = findTransaction(&g_app.txns, txId);
                recordEditHistory(&g_app.history, &before, after);
                collectCategories(&g_app.txns, g_app.categories, &g_app.catCount);
                saveTransactions(&g_app.txns);
                saveHistory(&g_app.history);
                refreshList();
                refreshHistoryList();
                runForecastCalculation();
                setStatus("Transaction updated and logged to history.");
                InvalidateRect(g_app.hContent, NULL, TRUE);
            }
            return 0;
        }

        case IDC_BTN_VIEW_HIST:
            openSelectedEntryHistory(hwnd);
            return 0;

        case IDC_BTN_DELETE: {
            int sel = ListView_GetNextItem(g_app.hList, -1, LVNI_SELECTED);
            if (sel < 0) {
                MessageBox(hwnd, "Please select a transaction to delete.", "Delete",
                           MB_OK | MB_ICONINFORMATION);
                return 0;
            }
            LVITEM lvi = {0};
            lvi.mask  = LVIF_PARAM;
            lvi.iItem = sel;
            ListView_GetItem(g_app.hList, &lvi);
            int txId = (int)lvi.lParam;
            if (MessageBox(hwnd, "Are you sure you want to delete this transaction?", "Confirm Delete",
                           MB_YESNO | MB_ICONQUESTION) == IDYES) {
                Transaction *t = findTransaction(&g_app.txns, txId);
                if (t) {
                    char details[MAX_DETAIL_LEN];
                    snprintf(details, sizeof(details),
                             "Deleted entry '%s' (Tk %.2f, %s)",
                             t->description, t->amount, t->category);
                    recordHistory(&g_app.history, txId, "DELETED", t, details);
                }
                deleteTransaction(&g_app.txns, txId);
                saveTransactions(&g_app.txns);
                saveHistory(&g_app.history);
                refreshList();
                refreshHistoryList();
                runForecastCalculation();
                setStatus("Transaction deleted and logged to history.");
                InvalidateRect(g_app.hContent, NULL, TRUE);
            }
            return 0;
        }

        case IDC_BTN_SETBUDGET: {
            g_budgetData.confirmed = 0;
            showModal(hwnd, SetBudgetWndProc, "Set Category Budget Limit", 365, 162);
            if (g_budgetData.confirmed) {
                setBudget(&g_app.budgets, g_budgetData.category, g_budgetData.limit);
                saveBudgets(&g_app.budgets);
                setStatus("Category budget limit updated.");
                InvalidateRect(g_app.hContent, NULL, TRUE);
            }
            return 0;
        }

        case IDC_BTN_EXPORTCSV: {
            system("if not exist exports mkdir exports 2>nul");
            if (exportCSV(&g_app.txns, "exports/transactions.csv")) {
                MessageBox(hwnd, "Transactions successfully exported to exports/transactions.csv", "Export Successful",
                           MB_OK | MB_ICONINFORMATION);
                setStatus("Exported to exports/transactions.csv");
            } else {
                MessageBox(hwnd, "Failed to write exports/transactions.csv", "Export Failed", MB_OK | MB_ICONERROR);
            }
            return 0;
        }

        case IDC_BTN_EXPORTRPT: {
            system("if not exist exports mkdir exports 2>nul");
            if (exportReport(&g_app.txns, &g_app.budgets, "exports/report.txt")) {
                MessageBox(hwnd, "Full financial report successfully generated at exports/report.txt", "Report Generated",
                           MB_OK | MB_ICONINFORMATION);
                setStatus("Report generated at exports/report.txt");
            } else {
                MessageBox(hwnd, "Failed to write exports/report.txt", "Export Failed", MB_OK | MB_ICONERROR);
            }
            return 0;
        }

        case IDC_BTN_LOGOUT: {
            saveTransactions(&g_app.txns);
            saveBudgets(&g_app.budgets);
            saveHistory(&g_app.history);
            g_app.isLoggedIn = 0;
            ShowWindow(hwnd, SW_HIDE);

            memset(&g_authData, 0, sizeof(g_authData));
            showModal(NULL, AuthWndProc, "SmartSpend - Sign In", 426, 384);
            if (g_authData.authenticated) {
                loadUserWorkspace(&g_authData.user);
                g_app.currentPage = PAGE_DASHBOARD;
                updatePageLayout();
                ShowWindow(hwnd, SW_SHOWNORMAL);
                UpdateWindow(hwnd);
            } else {
                DestroyWindow(hwnd);
            }
            return 0;
        }
        }
        return 0;
    }

    case WM_DESTROY:
        if (g_app.isLoggedIn) {
            saveTransactions(&g_app.txns);
            saveBudgets(&g_app.budgets);
            saveHistory(&g_app.history);
        }
        freeList(&g_app.txns);
        freeHistory(&g_app.history);
        cleanupFonts();
        DeleteObject(hSidebarBrush);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

/* ── WinMain Entry Point ──────────────────────────────── */
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev,
                   LPSTR lpCmd, int nCmdShow) {
    (void)hPrev;

    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES};
    InitCommonControlsEx(&icc);

    /* Ensure working directory matches executable folder when launched via Explorer */
    if (GetFileAttributes("src") == INVALID_FILE_ATTRIBUTES &&
        GetFileAttributes("data") == INVALID_FILE_ATTRIBUTES) {
        char exeDir[MAX_PATH];
        DWORD len = GetModuleFileName(NULL, exeDir, MAX_PATH);
        if (len > 0 && len < MAX_PATH) {
            char *slash = strrchr(exeDir, '\\');
            if (slash) {
                *slash = '\0';
                SetCurrentDirectory(exeDir);
            }
        }
    }

    /* Sample Data Commandline Mode */
    if (strstr(lpCmd, "--sample") != NULL) {
        TransactionList tmp;
        initList(&tmp);
        addSampleData(&tmp);
        saveTransactions(&tmp);
        freeList(&tmp);
        return 0;
    }

    /* Interactive CLI Terminal Mode */
    if (strstr(lpCmd, "--cli") != NULL) {
        if (!AttachConsole(ATTACH_PARENT_PROCESS)) {
            AllocConsole();
        }
        freopen("CONIN$", "r", stdin);
        freopen("CONOUT$", "w", stdout);
        freopen("CONOUT$", "w", stderr);

        while (1) {
            User currentUser;
            if (!runAuthCli(&currentUser)) break;

            setStorageUser(currentUser.username);

            TransactionList txns;
            BudgetList      budgets;
            HistoryList     history;
            char            categories[MAX_CATEGORIES][MAX_CAT_LEN];
            int             catCount = 0;

            initList(&txns);
            initHistory(&history);
            budgets.count = 0;

            loadTransactions(&txns);
            loadBudgets(&budgets);
            loadHistory(&history);
            backfillHistory(&history, &txns);
            initCategories(categories, &catCount);
            collectCategories(&txns, categories, &catCount);

            int beforeRec = txns.count;
            applyRecurring(&txns);
            for (int i = beforeRec; i < txns.count; i++) {
                char details[MAX_DETAIL_LEN];
                snprintf(details, sizeof(details),
                         "Auto-generated recurring expense (Tk %.2f)",
                         txns.items[i].amount);
                recordHistory(&history, txns.items[i].id, "RECURRING",
                              &txns.items[i], details);
            }
            saveTransactions(&txns);
            saveHistory(&history);

            int relogin = runCliMenu(&currentUser, &txns, &budgets, &history,
                                     categories, &catCount);
            freeList(&txns);
            freeHistory(&history);
            if (!relogin) break;
        }
        return 0;
    }

    initFonts();

    /* Register Main Window Class */
    WNDCLASSEX wcMain    = {0};
    wcMain.cbSize        = sizeof(wcMain);
    wcMain.lpfnWndProc   = MainWndProc;
    wcMain.hInstance     = hInst;
    wcMain.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wcMain.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wcMain.lpszClassName = CLS_MAIN;
    wcMain.hIcon         = LoadIcon(NULL, IDI_APPLICATION);
    wcMain.hIconSm       = LoadIcon(NULL, IDI_APPLICATION);
    RegisterClassEx(&wcMain);

    /* Register Content Child Window Class */
    WNDCLASSEX wcContent    = {0};
    wcContent.cbSize        = sizeof(wcContent);
    wcContent.lpfnWndProc   = ContentWndProc;
    wcContent.hInstance     = hInst;
    wcContent.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wcContent.hbrBackground = CreateSolidBrush(CLR_BG);
    wcContent.lpszClassName = CLS_CONTENT;
    RegisterClassEx(&wcContent);

    /* Register Dialog Class */
    WNDCLASSEX wcDlg    = {0};
    wcDlg.cbSize        = sizeof(wcDlg);
    wcDlg.lpfnWndProc   = DefWindowProc;
    wcDlg.hInstance     = hInst;
    wcDlg.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wcDlg.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wcDlg.lpszClassName = CLS_DIALOG;
    RegisterClassEx(&wcDlg);

    /* Authenticate User before launching Main Window */
    memset(&g_authData, 0, sizeof(g_authData));
    showModal(NULL, AuthWndProc, "SmartSpend - Sign In", 426, 384);
    if (!g_authData.authenticated) {
        cleanupFonts();
        return 0;
    }

    /* Create Main Application Window */
    HWND hMain = CreateWindowEx(
        0, CLS_MAIN, "SmartSpend - Personal Finance Tracker",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, 1180, 760,
        NULL, NULL, hInst, NULL
    );
    if (!hMain) {
        cleanupFonts();
        return 1;
    }

    loadUserWorkspace(&g_authData.user);
    ShowWindow(hMain, (nCmdShow == SW_HIDE || nCmdShow == 0) ? SW_SHOWNORMAL : nCmdShow);
    UpdateWindow(hMain);

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return (int)msg.wParam;
}
