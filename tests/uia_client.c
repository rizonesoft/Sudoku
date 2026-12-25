/* A screen reader's side of Windows, for the tests: it finds the elements of another program's window by
   name, uses their patterns, and writes down where the focus went and what was said. It reads one step a line
   from its input and answers with one line:

   - get NAME: name|value|enabled|toggled|expanded|selected of the element
   - invoke NAME, and toggle, expand, collapse, select, close, scroll: the pattern of that name
   - set VALUE|NAME: puts a value in the element
   - focus NAME: asks for the keyboard
   - focused NAME: "yes" when the element says that it has the keyboard, or "no"
   - grid NAME: how many squares the grid gives by row and column, each with the name of its place
   - keep NAME: holds on to the element, also when it has gone
   - kept VERB: uses the held element, with get or a pattern as above
   - help NAME: why it is off, or what it is for
   - where NAME: "seen" or "out of sight", then the name of what Windows finds at the middle of its box
   - box NAME: where it is on the screen, in pixels
   - names: each element as its name, "~" and whether it can be used, divided by "|"
   - heard: what was heard since the last time, "focus NAME" and "say TEXT", divided by "|"

   A NAME that ends with "*" is the beginning of one. "none" says that there is no such element. With "read"
   after the window's number it takes no steps: it reads every element again and again until the window has
   gone. With "behind" it leaves the window where it is. */
#define _WIN32_WINNT 0x0a00
#define COBJMACROS
#define CINTERFACE
#define INITGUID
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <oleauto.h>
#include <uiautomation.h>

static CRITICAL_SECTION lock;
static wchar_t heard[32768];
static volatile LONG events;
static IUIAutomation *uia;
static HWND window; // the one that this client looks at

static void hear(const wchar_t *what, const wchar_t *text) {
    EnterCriticalSection(&lock);
    if (wcslen(heard) + wcslen(what) + wcslen(text) + 2 < sizeof heard / sizeof heard[0]) {
        if (*heard)
            wcscat(heard, L"|");
        wcscat(heard, what);
        wcscat(heard, text);
    }
    LeaveCriticalSection(&lock);
    InterlockedIncrement(&events);
}
// The two handlers live as long as the program, so nothing counts their references.
static ULONG STDMETHODCALLTYPE focus_keep(IUIAutomationFocusChangedEventHandler *self) {
    (void)self;
    return 2;
}
static HRESULT STDMETHODCALLTYPE focus_query(IUIAutomationFocusChangedEventHandler *self, REFIID id,
                                             void **out) {
    bool ours = IsEqualIID(id, &IID_IUnknown) || IsEqualIID(id, &IID_IUIAutomationFocusChangedEventHandler);
    *out = ours ? self : NULL;
    return ours ? S_OK : E_NOINTERFACE;
}
/* Windows tells of the focus in every program, and of windows of its own that it puts over this one, such as
   the indicator of the input. What the program draws has its process and no window of its own. */
static bool in_window(IUIAutomationElement *element) {
    int process = 0;
    DWORD wanted = 0;
    UIA_HWND own = NULL;
    GetWindowThreadProcessId(window, &wanted);
    return SUCCEEDED(IUIAutomationElement_get_CachedProcessId(element, &process)) &&
           SUCCEEDED(IUIAutomationElement_get_CachedNativeWindowHandle(element, &own)) &&
           (DWORD)process == wanted && (!own || (HWND)own == window);
}
static HRESULT STDMETHODCALLTYPE focus_moved(IUIAutomationFocusChangedEventHandler *self,
                                             IUIAutomationElement *element) {
    (void)self;
    BSTR name = NULL;
    if (element && in_window(element) && SUCCEEDED(IUIAutomationElement_get_CachedName(element, &name)) &&
        name)
        hear(L"focus ", name);
    SysFreeString(name);
    return S_OK;
}
static IUIAutomationFocusChangedEventHandlerVtbl focus_table = {focus_query, focus_keep, focus_keep,
                                                                focus_moved};
static IUIAutomationFocusChangedEventHandler focus = {&focus_table};

static ULONG STDMETHODCALLTYPE said_keep(IUIAutomationNotificationEventHandler *self) {
    (void)self;
    return 2;
}
static HRESULT STDMETHODCALLTYPE said_query(IUIAutomationNotificationEventHandler *self, REFIID id,
                                            void **out) {
    bool ours = IsEqualIID(id, &IID_IUnknown) || IsEqualIID(id, &IID_IUIAutomationNotificationEventHandler);
    *out = ours ? self : NULL;
    return ours ? S_OK : E_NOINTERFACE;
}
static HRESULT STDMETHODCALLTYPE said(IUIAutomationNotificationEventHandler *self,
                                      IUIAutomationElement *element, enum NotificationKind kind,
                                      enum NotificationProcessing processing, BSTR text, BSTR activity) {
    (void)self, (void)element, (void)kind, (void)processing, (void)activity;
    hear(L"say ", text ? text : L"");
    return S_OK;
}
static IUIAutomationNotificationEventHandlerVtbl said_table = {said_query, said_keep, said_keep, said};
static IUIAutomationNotificationEventHandler notifications = {&said_table};

static void answer(const wchar_t *text) {
    static char line[sizeof heard * 2];
    if (!WideCharToMultiByte(CP_UTF8, 0, text, -1, line, sizeof line, NULL, NULL))
        strcpy(line, "too long");
    puts(line);
    fflush(stdout);
}
/* The first element with this name, in the order in which a reader walks. */
static IUIAutomationElement *find(IUIAutomationElement *root, const wchar_t *name) {
    IUIAutomationCondition *any = NULL;
    IUIAutomationElementArray *all = NULL;
    IUIAutomationElement *found = NULL;
    int count = 0;
    size_t n = wcslen(name);
    bool begins = n && name[n - 1] == '*';
    // The control view is what a reader walks: a page under a dialog is not in it.
    if (FAILED(IUIAutomation_get_ControlViewCondition(uia, &any)) ||
        FAILED(IUIAutomationElement_FindAll(root, TreeScope_Subtree, any, &all)) || !all)
        return NULL;
    IUIAutomationElementArray_get_Length(all, &count);
    for (int i = 0; i < count && !found; i++) {
        IUIAutomationElement *e = NULL;
        BSTR own = NULL;
        BSTR id = NULL;
        CONTROLTYPEID type = 0;
        if (FAILED(IUIAutomationElementArray_GetElement(all, i, &e)))
            continue;
        IUIAutomationElement_get_CurrentName(e, &own);
        IUIAutomationElement_get_CurrentControlType(e, &type);
        IUIAutomationElement_get_CurrentAutomationId(e, &id);
        // A menu has the name of its button, and Windows adds the buttons of a title bar, also a Close, which
        // have an identifier and the program's own have none.
        if (own && type != UIA_MenuControlTypeId && (!id || !*id) &&
            (begins ? !wcsncmp(own, name, n - 1) : !wcscmp(own, name))) {
            IUIAutomationElement_AddRef(e);
            found = e;
        }
        SysFreeString(own);
        SysFreeString(id);
        IUIAutomationElement_Release(e);
    }
    IUIAutomationElementArray_Release(all);
    IUIAutomationCondition_Release(any);
    return found;
}
static HRESULT act(IUIAutomationElement *e, const wchar_t *how, const wchar_t *value) {
    HRESULT r = E_INVALIDARG;
#define USE(type, id, call)                                                                                  \
    {                                                                                                        \
        type *p = NULL;                                                                                      \
        r = IUIAutomationElement_GetCurrentPatternAs(e, id, &IID_##type, (void **)&p);                       \
        if (FAILED(r) || !p)                                                                                 \
            return E_NOINTERFACE;                                                                            \
        r = call;                                                                                            \
        type##_Release(p);                                                                                   \
    }
    if (!wcscmp(how, L"invoke"))
        USE(IUIAutomationInvokePattern, UIA_InvokePatternId, IUIAutomationInvokePattern_Invoke(p))
    else if (!wcscmp(how, L"toggle"))
        USE(IUIAutomationTogglePattern, UIA_TogglePatternId, IUIAutomationTogglePattern_Toggle(p))
    else if (!wcscmp(how, L"expand"))
        USE(IUIAutomationExpandCollapsePattern, UIA_ExpandCollapsePatternId,
            IUIAutomationExpandCollapsePattern_Expand(p))
    else if (!wcscmp(how, L"collapse"))
        USE(IUIAutomationExpandCollapsePattern, UIA_ExpandCollapsePatternId,
            IUIAutomationExpandCollapsePattern_Collapse(p))
    else if (!wcscmp(how, L"select"))
        USE(IUIAutomationSelectionItemPattern, UIA_SelectionItemPatternId,
            IUIAutomationSelectionItemPattern_Select(p))
    else if (!wcscmp(how, L"close"))
        USE(IUIAutomationWindowPattern, UIA_WindowPatternId, IUIAutomationWindowPattern_Close(p))
    else if (!wcscmp(how, L"scroll"))
        USE(IUIAutomationScrollItemPattern, UIA_ScrollItemPatternId,
            IUIAutomationScrollItemPattern_ScrollIntoView(p))
    else if (!wcscmp(how, L"focus"))
        r = IUIAutomationElement_SetFocus(e);
    else if (!wcscmp(how, L"set") && value) {
        BSTR text = SysAllocString(value);
        USE(IUIAutomationValuePattern, UIA_ValuePatternId, IUIAutomationValuePattern_SetValue(p, text))
        SysFreeString(text);
    }
    return r;
}
/* A number of a pattern, -1 without that pattern. */
static int number(IUIAutomationElement *e, PROPERTYID has, PROPERTYID property) {
    VARIANT v;
    VariantInit(&v);
    int n = -1;
    if (SUCCEEDED(IUIAutomationElement_GetCurrentPropertyValue(e, has, &v)) && v.vt == VT_BOOL && v.boolVal) {
        VariantClear(&v);
        if (SUCCEEDED(IUIAutomationElement_GetCurrentPropertyValue(e, property, &v)))
            n = v.vt == VT_BOOL ? v.boolVal != 0 : v.vt == VT_I4 ? (int)v.lVal : -1;
    }
    VariantClear(&v);
    return n;
}
static void get(IUIAutomationElement *e) {
    wchar_t line[2048];
    BSTR name = NULL;
    BOOL enabled = 0;
    VARIANT value;
    VariantInit(&value);
    IUIAutomationElement_get_CurrentName(e, &name);
    IUIAutomationElement_get_CurrentIsEnabled(e, &enabled);
    IUIAutomationElement_GetCurrentPropertyValue(e, UIA_ValueValuePropertyId, &value);
    swprintf(line, sizeof line / sizeof line[0], L"%ls|%ls|%d|%d|%d|%d", name ? name : L"",
             value.vt == VT_BSTR && value.bstrVal ? value.bstrVal : L"", enabled ? 1 : 0,
             number(e, UIA_IsTogglePatternAvailablePropertyId, UIA_ToggleToggleStatePropertyId),
             number(e, UIA_IsExpandCollapsePatternAvailablePropertyId,
                    UIA_ExpandCollapseExpandCollapseStatePropertyId),
             number(e, UIA_IsSelectionItemPatternAvailablePropertyId, UIA_SelectionItemIsSelectedPropertyId));
    answer(line);
    VariantClear(&value);
    SysFreeString(name);
}
static void help(IUIAutomationElement *e) {
    BSTR text = NULL;
    IUIAutomationElement_get_CurrentHelpText(e, &text);
    answer(text ? text : L"");
    SysFreeString(text);
}
static void where(IUIAutomationElement *e) {
    BOOL away = 0;
    RECT box = {0};
    IUIAutomationElement *there = NULL;
    BSTR name = NULL;
    IUIAutomationElement_get_CurrentIsOffscreen(e, &away);
    IUIAutomationElement_get_CurrentBoundingRectangle(e, &box);
    POINT middle = {(box.left + box.right) / 2, (box.top + box.bottom) / 2};
    if (SUCCEEDED(IUIAutomation_ElementFromPoint(uia, middle, &there)) && there) {
        IUIAutomationElement_get_CurrentName(there, &name);
        IUIAutomationElement_Release(there);
    }
    wchar_t line[2048];
    swprintf(line, sizeof line / sizeof line[0], L"%ls|%ls", away ? L"out of sight" : L"seen",
             name ? name : L"");
    answer(line);
    SysFreeString(name);
}
static void grid(IUIAutomationElement *e) {
    IUIAutomationGridPattern *p = NULL;
    int rows = 0, columns = 0, right = 0;
    if (SUCCEEDED(IUIAutomationElement_GetCurrentPatternAs(e, UIA_GridPatternId,
                                                           &IID_IUIAutomationGridPattern, (void **)&p)) &&
        p) {
        IUIAutomationGridPattern_get_CurrentRowCount(p, &rows);
        IUIAutomationGridPattern_get_CurrentColumnCount(p, &columns);
        for (int i = 0; i < rows * columns; i++) {
            IUIAutomationElement *square = NULL;
            BSTR name = NULL;
            wchar_t place[32];
            swprintf(place, 32, L"Row %d, column %d, ", i / columns + 1, i % columns + 1);
            if (SUCCEEDED(IUIAutomationGridPattern_GetItem(p, i / columns, i % columns, &square)) && square) {
                IUIAutomationElement_get_CurrentName(square, &name);
                right += name && !wcsncmp(name, place, wcslen(place));
                SysFreeString(name);
                IUIAutomationElement_Release(square);
            }
        }
        IUIAutomationGridPattern_Release(p);
    }
    wchar_t line[32];
    swprintf(line, 32, L"%d of %d by %d", right, rows, columns);
    answer(line);
}
/* Where the element is on the screen, in pixels. */
static void place(IUIAutomationElement *e) {
    RECT r = {0};
    wchar_t line[64];
    HRESULT done = IUIAutomationElement_get_CurrentBoundingRectangle(e, &r);
    swprintf(line, 64, L"%ld %ld %ld %ld", r.left, r.top, r.right, r.bottom);
    answer(SUCCEEDED(done) ? line : L"failed");
}
/* Each element by its name and whether it can be used. */
static void names(IUIAutomationElement *root) {
    static wchar_t all[32768];
    IUIAutomationCondition *any = NULL;
    IUIAutomationCacheRequest *ask = NULL;
    IUIAutomationElementArray *found = NULL;
    int count = 0;
    size_t n = 0;
    *all = 0;
    if (SUCCEEDED(IUIAutomation_get_ControlViewCondition(uia, &any)) &&
        SUCCEEDED(IUIAutomation_CreateCacheRequest(uia, &ask)) &&
        SUCCEEDED(IUIAutomationCacheRequest_AddProperty(ask, UIA_NamePropertyId)) &&
        SUCCEEDED(IUIAutomationCacheRequest_AddProperty(ask, UIA_IsEnabledPropertyId)) &&
        SUCCEEDED(IUIAutomationCacheRequest_AddProperty(ask, UIA_AutomationIdPropertyId)) &&
        SUCCEEDED(IUIAutomationElement_FindAllBuildCache(root, TreeScope_Subtree, any, ask, &found)) && found)
        IUIAutomationElementArray_get_Length(found, &count);
    for (int i = 0; i < count; i++) {
        IUIAutomationElement *e = NULL;
        BSTR name = NULL, id = NULL;
        BOOL enabled = 0;
        if (FAILED(IUIAutomationElementArray_GetElement(found, i, &e)) || !e)
            continue;
        IUIAutomationElement_get_CachedName(e, &name);
        IUIAutomationElement_get_CachedAutomationId(e, &id);
        IUIAutomationElement_get_CachedIsEnabled(e, &enabled);
        if (name && *name && (!id || !*id) && n + wcslen(name) + 4 < sizeof all / sizeof all[0])
            n += (size_t)swprintf(all + n, sizeof all / sizeof all[0] - n, L"%ls%ls~%d", n ? L"|" : L"", name,
                                  enabled ? 1 : 0);
        SysFreeString(name);
        SysFreeString(id);
        IUIAutomationElement_Release(e);
    }
    if (found)
        IUIAutomationElementArray_Release(found);
    if (ask)
        IUIAutomationCacheRequest_Release(ask);
    if (any)
        IUIAutomationCondition_Release(any);
    answer(all);
}
static void use(IUIAutomationElement *e, const wchar_t *how, const wchar_t *value) {
    BSTR name = NULL;
    HRESULT r = !wcscmp(how, L"get") ? IUIAutomationElement_get_CurrentName(e, &name) : act(e, how, value);
    wchar_t failed[32];
    SysFreeString(name);
    swprintf(failed, 32, L"failed %08lx", (unsigned long)r);
    answer(SUCCEEDED(r) ? L"done" : failed);
}
/* Reads until the window has gone. What is asked in between may fail, and nothing may hang. */
static int read_all(IUIAutomationElement *root, HWND window) {
    IUIAutomationCondition *all = NULL;
    IUIAutomation_CreateTrueCondition(uia, &all);
    int names = 0;
    while (all && IsWindow(window)) {
        IUIAutomationElementArray *found = NULL;
        int count = 0;
        if (FAILED(IUIAutomationElement_FindAll(root, TreeScope_Subtree, all, &found)) || !found)
            continue;
        IUIAutomationElementArray_get_Length(found, &count);
        for (int i = 0; i < count; i++) {
            IUIAutomationElement *e = NULL;
            BSTR name = NULL;
            RECT box;
            if (FAILED(IUIAutomationElementArray_GetElement(found, i, &e)) || !e)
                continue;
            names += SUCCEEDED(IUIAutomationElement_get_CurrentName(e, &name)) && name && *name;
            IUIAutomationElement_get_CurrentBoundingRectangle(e, &box);
            SysFreeString(name);
            IUIAutomationElement_Release(e);
        }
        IUIAutomationElementArray_Release(found);
    }
    printf("%d\n", names);
    return 0;
}
static void step(IUIAutomationElement *root, wchar_t *line) {
    static IUIAutomationElement *held;
    if (!wcscmp(line, L"heard")) {
        // Events come from other threads: all are here once none came for a while.
        LONG before;
        do {
            before = events;
            Sleep(400);
        } while (before != events);
        EnterCriticalSection(&lock);
        static wchar_t all[sizeof heard / sizeof heard[0]];
        wcscpy(all, heard);
        *heard = 0;
        LeaveCriticalSection(&lock);
        answer(all);
        return;
    }
    if (!wcscmp(line, L"names")) {
        names(root);
        return;
    }
    wchar_t *name = wcschr(line, ' '), *value = NULL;
    if (!name) {
        answer(L"what?");
        return;
    }
    *name++ = 0;
    if (!wcscmp(line, L"set")) {
        value = name;
        if (!(name = wcschr(name, '|'))) {
            answer(L"what?");
            return;
        }
        *name++ = 0;
    }
    if (!wcscmp(line, L"kept")) {
        if (held)
            use(held, name, NULL);
        else
            answer(L"none");
        return;
    }
    IUIAutomationElement *e = find(root, name);
    if (!e) {
        answer(L"none");
        return;
    }
    if (!wcscmp(line, L"get"))
        get(e);
    else if (!wcscmp(line, L"help"))
        help(e);
    else if (!wcscmp(line, L"focused")) {
        BOOL has = FALSE;
        answer(FAILED(IUIAutomationElement_get_CurrentHasKeyboardFocus(e, &has)) ? L"failed"
               : has                                                             ? L"yes"
                                                                                 : L"no");
    } else if (!wcscmp(line, L"where"))
        where(e);
    else if (!wcscmp(line, L"grid"))
        grid(e);
    else if (!wcscmp(line, L"box"))
        place(e);
    else if (!wcscmp(line, L"keep")) {
        if (held)
            IUIAutomationElement_Release(held);
        held = e;
        IUIAutomationElement_AddRef(held);
        answer(L"done");
    } else
        use(e, line, value);
    IUIAutomationElement_Release(e);
}
int main(int count, char **args) {
    IUIAutomationElement *root = NULL;
    IUIAutomation5 *five = NULL;
    IUIAutomationCacheRequest *with_name = NULL;
    InitializeCriticalSection(&lock);
    SetProcessDpiAwarenessContext(
        DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); // boxes in pixels of the screen
    window = count >= 2 ? (HWND)(uintptr_t)strtoull(args[1], NULL, 10) : NULL;
    if (!window || FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED)) ||
        FAILED(CoCreateInstance(&CLSID_CUIAutomation8, NULL, CLSCTX_INPROC_SERVER, &IID_IUIAutomation,
                                (void **)&uia)) ||
        FAILED(IUIAutomation_ElementFromHandle(uia, window, &root)) || !root ||
        FAILED(IUIAutomation_QueryInterface(uia, &IID_IUIAutomation5, (void **)&five)) ||
        // The name comes with the event, for a menu may have closed before this process gets to it.
        FAILED(IUIAutomation_CreateCacheRequest(uia, &with_name)) ||
        FAILED(IUIAutomationCacheRequest_AddProperty(with_name, UIA_NamePropertyId)) ||
        FAILED(IUIAutomationCacheRequest_AddProperty(with_name, UIA_ProcessIdPropertyId)) ||
        FAILED(IUIAutomationCacheRequest_AddProperty(with_name, UIA_NativeWindowHandlePropertyId)) ||
        FAILED(IUIAutomation_AddFocusChangedEventHandler(uia, with_name, &focus)) ||
        FAILED(IUIAutomation5_AddNotificationEventHandler(five, root, TreeScope_Subtree, NULL,
                                                          &notifications))) {
        fputs("no UI Automation for this window\n", stderr);
        return 1;
    }
    // Windows first brings the window to the front, and waits two seconds for that on a desktop that nobody
    // sees.
    IUIAutomation2 *two = NULL;
    if (count == 3 && !strcmp(args[2], "behind") &&
        (FAILED(IUIAutomation_QueryInterface(uia, &IID_IUIAutomation2, (void **)&two)) ||
         FAILED(IUIAutomation2_put_AutoSetFocus(two, FALSE))))
        return 1;
    answer(L"ready");
    if (count == 3 && !strcmp(args[2], "read"))
        return read_all(root, window);
    static char line[4096];
    static wchar_t wide[4096];
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\r\n")] = 0;
        if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, line, -1, wide, 4096))
            step(root, wide);
        else
            answer(L"what?");
    }
    IUIAutomation_RemoveAllEventHandlers(uia);
    return 0;
}
