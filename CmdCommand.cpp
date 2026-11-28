#include <windows.h>
#include <shobjidl_core.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shellapi.h>
#include <string>

#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "advapi32.lib")

#pragma comment(linker, "/export:DllGetClassObject")
#pragma comment(linker, "/export:DllCanUnloadNow")

// Store module handle to locate bundled Assets folder inside WindowsApps
static HMODULE g_hModule = nullptr;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        g_hModule = hModule;
        DisableThreadLibraryCalls(hModule);
    }
    return TRUE;
}

// CLSID: {D3A8E4F1-6B22-4D90-9E11-5A8E893C4177}
static const CLSID CLSID_CmdCommand = 
    { 0xd3a8e4f1, 0x6b22, 0x4d90, { 0x9e, 0x11, 0x5a, 0x8e, 0x89, 0x3c, 0x41, 0x77 } };

class CmdCommand : public IExplorerCommand, public IObjectWithSelection, public IObjectWithSite
{
    LONG m_cRef = 1;
    IUnknown* m_pSite = nullptr;

public:
    ~CmdCommand() {
        if (m_pSite) { m_pSite->Release(); m_pSite = nullptr; }
    }

    IFACEMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        static const QITAB qit[] = {
            QITABENT(CmdCommand, IExplorerCommand),
            QITABENT(CmdCommand, IObjectWithSelection),
            QITABENT(CmdCommand, IObjectWithSite),
            { 0 },
        };
        return QISearch(this, qit, riid, ppv);
    }
    IFACEMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_cRef); }
    IFACEMETHODIMP_(ULONG) Release() override {
        LONG cRef = InterlockedDecrement(&m_cRef);
        if (cRef == 0) delete this;
        return cRef;
    }

    IFACEMETHODIMP SetSite(IUnknown* pUnkSite) override {
        if (m_pSite) { m_pSite->Release(); m_pSite = nullptr; }
        if (pUnkSite) {
            m_pSite = pUnkSite;
            m_pSite->AddRef();
        }
        return S_OK;
    }
    IFACEMETHODIMP GetSite(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        return m_pSite ? m_pSite->QueryInterface(riid, ppv) : E_NOINTERFACE;
    }

    IFACEMETHODIMP SetSelection(IShellItemArray*) override { return S_OK; }
    IFACEMETHODIMP GetSelection(REFIID, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        return E_NOINTERFACE;
    }

    std::wstring GetCurrentFolderFromSite() {
        if (!m_pSite) return L"";

        std::wstring result;
        IServiceProvider* pProvider = nullptr;
        if (SUCCEEDED(m_pSite->QueryInterface(IID_PPV_ARGS(&pProvider)))) {
            IShellBrowser* pBrowser = nullptr;
            if (SUCCEEDED(pProvider->QueryService(IID_IShellBrowser, IID_PPV_ARGS(&pBrowser)))) {
                IShellView* pView = nullptr;
                if (SUCCEEDED(pBrowser->QueryActiveShellView(&pView))) {
                    IFolderView* pFolderView = nullptr;
                    if (SUCCEEDED(pView->QueryInterface(IID_PPV_ARGS(&pFolderView)))) {
                        IShellItem* pFolderItem = nullptr;
                        if (SUCCEEDED(pFolderView->GetFolder(IID_PPV_ARGS(&pFolderItem)))) {
                            PWSTR rawPath = nullptr;
                            if (SUCCEEDED(pFolderItem->GetDisplayName(SIGDN_FILESYSPATH, &rawPath))) {
                                result = rawPath;
                                CoTaskMemFree(rawPath);
                            }
                            pFolderItem->Release();
                        }
                        pFolderView->Release();
                    }
                    pView->Release();
                }
                pBrowser->Release();
            }
            pProvider->Release();
        }
        return result;
    }

    IFACEMETHODIMP GetTitle(IShellItemArray*, PWSTR* ppszName) override {
        return SHStrDupW(L"Command Prompt", ppszName);
    }

    IFACEMETHODIMP GetIcon(IShellItemArray*, PWSTR* ppszIcon) override {
        if (!ppszIcon) return E_POINTER;

        DWORD useModern = 1;
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\CommandPrompt-ContextMenu", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            DWORD data = 0;
            DWORD size = sizeof(data);
            if (RegQueryValueExW(hKey, L"ModernIcon", nullptr, nullptr, (LPBYTE)&data, &size) == ERROR_SUCCESS) {
                useModern = data;
            }
            RegCloseKey(hKey);
        }

        // Option 1: Use the bundled Terminal icon PNG inside WindowsApps
        if (useModern == 1) {
            WCHAR packageDir[MAX_PATH] = { 0 };
            if (GetModuleFileNameW(g_hModule, packageDir, MAX_PATH)) {
                PathRemoveFileSpecW(packageDir);
                WCHAR iconPath[MAX_PATH] = { 0 };
                
                // Try bundled Assets\icon.png first, then Square44x44Logo.png
                PathCombineW(iconPath, packageDir, L"Assets\\icon.png");
                if (PathFileExistsW(iconPath)) {
                    return SHStrDupW(iconPath, ppszIcon);
                }

                PathCombineW(iconPath, packageDir, L"Assets\\Square44x44Logo.png");
                if (PathFileExistsW(iconPath)) {
                    return SHStrDupW(iconPath, ppszIcon);
                }
            }
        }

        // Option 2: Classic Command Prompt icon
        return SHStrDupW(L"C:\\Windows\\System32\\cmd.exe,0", ppszIcon);
    }

    IFACEMETHODIMP GetToolTip(IShellItemArray*, PWSTR* ppszInfo) override {
        if (ppszInfo) *ppszInfo = nullptr;
        return E_NOTIMPL;
    }
    IFACEMETHODIMP GetCanonicalName(GUID* pguid) override {
        if (!pguid) return E_POINTER;
        *pguid = CLSID_CmdCommand;
        return S_OK;
    }

    IFACEMETHODIMP GetState(IShellItemArray* psiItemArray, BOOL fOkToBeSlow, EXPCMDSTATE* pCmdState) override {
        if (!pCmdState) return E_POINTER;

        if (!fOkToBeSlow) {
            *pCmdState = ECS_HIDDEN;
            return S_OK;
        }

        if (psiItemArray) {
            DWORD count = 0;
            if (SUCCEEDED(psiItemArray->GetCount(&count)) && count > 0) {
                *pCmdState = ECS_HIDDEN;
                return S_OK;
            }
        }

        std::wstring folder = GetCurrentFolderFromSite();
        if (folder.empty() || !PathFileExistsW(folder.c_str())) {
            *pCmdState = ECS_HIDDEN;
            return S_OK;
        }

        *pCmdState = ECS_ENABLED;
        return S_OK;
    }

    IFACEMETHODIMP GetFlags(EXPCMDFLAGS* pFlags) override {
        if (!pFlags) return E_POINTER;
        *pFlags = ECF_DEFAULT;
        return S_OK;
    }
    IFACEMETHODIMP EnumSubCommands(IEnumExplorerCommand** ppEnum) override {
        if (ppEnum) *ppEnum = nullptr;
        return E_NOTIMPL;
    }

    IFACEMETHODIMP Invoke(IShellItemArray*, IBindCtx*) override {
        std::wstring targetDir = GetCurrentFolderFromSite();

        if (targetDir.empty() || !PathFileExistsW(targetDir.c_str())) {
            return S_OK;
        }

        ShellExecuteW(nullptr, L"open", L"C:\\Windows\\System32\\cmd.exe", nullptr, targetDir.c_str(), SW_SHOWNORMAL);
        return S_OK;
    }
};

class ClassFactory : public IClassFactory {
    LONG m_cRef = 1;
public:
    IFACEMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IClassFactory) {
            *ppv = static_cast<IClassFactory*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    IFACEMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_cRef); }
    IFACEMETHODIMP_(ULONG) Release() override {
        LONG cRef = InterlockedDecrement(&m_cRef);
        if (cRef == 0) delete this;
        return cRef;
    }
    IFACEMETHODIMP CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (pUnkOuter) return CLASS_E_NOAGGREGATION;

        CmdCommand* pCmd = new CmdCommand();
        HRESULT hr = pCmd->QueryInterface(riid, ppv);
        pCmd->Release();
        return hr;
    }
    IFACEMETHODIMP LockServer(BOOL) override { return S_OK; }
};

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, void** ppv) {
    if (!ppv) return E_POINTER;
    *ppv = nullptr;
    if (rclsid == CLSID_CmdCommand) {
        ClassFactory* pFactory = new ClassFactory();
        HRESULT hr = pFactory->QueryInterface(riid, ppv);
        pFactory->Release();
        return hr;
    }
    return CLASS_E_CLASSNOTAVAILABLE;
}

STDAPI DllCanUnloadNow() { return S_OK; }
