/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Standalone MinGW test (-lruntimeobject -lole32). Set WINE_PACKAGE_MANIFEST
 * to the launcher tests/fixtures/AppxManifest.xml before running. */
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <stdio.h>
#include <assert.h>

typedef struct object { HRESULT (WINAPI **v)(void *, ...); } object;
#define call(p,n,...) ((p)->v[n](p, ##__VA_ARGS__))
static object *activate(const WCHAR *name, const WCHAR *id)
{
    HSTRING str;
    GUID iid;
    object *p = NULL;
    assert(SUCCEEDED(IIDFromString(id, &iid)));
    assert(SUCCEEDED(WindowsCreateString(name, wcslen(name), &str)));
    assert(SUCCEEDED(RoGetActivationFactory(str, &iid, (void **)&p)));
    WindowsDeleteString(str);
    return p;
}

int main(void)
{
    object *factory, *pkg, *id, *view, *iterable, *iterator, *other;
    GUID iid;
    HSTRING name;
    UINT32 count = 1, kind = 99;
    BYTE flag = 1;

    assert(SUCCEEDED(RoInitialize(RO_INIT_MULTITHREADED)));
    factory = activate(L"Windows.ApplicationModel.Package", L"{4e534bdf-2960-4878-97a4-9624deb72f2d}");
    assert(!call(factory, 6, &pkg));
    assert(!call(pkg, 6, &id));
    assert(!call(id, 6, &name));
    assert(!wcscmp(WindowsGetStringRawBuffer(name, NULL), L"Microsoft.MinecraftUWP"));
    WindowsDeleteString(name);
    name = (HSTRING)1;
    assert(!call(id, 9, &name) && !name);
    call(id, 2);
    IIDFromString(L"{a6612fb6-7688-4ace-95fb-359538e7aa01}", &iid);
    assert(call(pkg, 0, &iid, NULL) == E_POINTER);
    assert(!call(pkg, 0, &iid, &other));
    assert(!call(other, 12, &flag) && !flag);
    call(other, 2);
    IIDFromString(L"{65aed1ae-b95b-450c-882b-6255187f397e}", &iid);
    assert(!call(pkg, 0, &iid, &other));
    assert(!call(other, 6, &kind) && !kind);
    flag = 1;
    assert(!call(other, 7, &flag) && !flag);
    call(other, 2);
    assert(!call(pkg, 9, &view));
    assert(!call(view, 7, &count) && !count);
    IIDFromString(L"{69ad6aa7-0c49-5f27-a5eb-ef4d59467b6d}", &iid);
    assert(!call(view, 0, &iid, &iterable));
    assert(!call(iterable, 6, &iterator));
    call(iterable, 2);
    call(view, 2);
    flag = 1;
    assert(!call(iterator, 7, &flag) && !flag);
    assert(call(iterator, 6, &other) == (HRESULT)0x8000000b && !other);
    call(iterator, 2);
    call(pkg, 2);
    call(factory, 2);
    RoUninitialize();
    puts("ok: package identity, registration and iterable graph");
    return 0;
}
