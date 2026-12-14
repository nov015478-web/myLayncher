#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
#include <filesystem>
#include <jni.h>

#include <random>
#include <unordered_map>
#include <fstream>
#include <cstdint>
#include <vector>
#include <limits>
#include <string>
#include <thread>

#include <sys/types.h>
#include <sys/mman.h>
#include <unistd.h>

#include <GLES/egl.h>

#include "backends/imgui_impl_opengl3.h"
#include "imgui.h"

#include "dobby.h"

#include "libil2cpp/il2cpp-api-types.h"
#include "libil2cpp/il2cpp-object-internals.h"

#include "libil2cpp/il2cpp.h"
#include "math/unity.h"

#include "log.h"

// extern "C"
// {
// #include <pattern/pattern.h>
// }

#include <mutex>
std::mutex imgui_input_mutex;

static void il2cpp_hook(const MethodInfo* info, Il2CppMethodPointer* fake, Il2CppMethodPointer** orig)
{
    MethodInfo* method = (MethodInfo*)info;

    *orig = (Il2CppMethodPointer *)method->methodPointer;
    method->methodPointer = (Il2CppMethodPointer)fake;
}

#define HOOK(m, f, o) \
    il2cpp_hook(m, (Il2CppMethodPointer*)f, (Il2CppMethodPointer**)&o)

EGLBoolean (*EglSwapBuffers)(EGLDisplay dpy, EGLSurface surface);
EGLBoolean _EglSwapBuffers(EGLDisplay dpy, EGLSurface surface);

template <typename R, typename ...Args>
static R invoke(const MethodInfo* method, Il2CppObject* obj, Args &&...args)
{
    if (method == NULL)
        assert(method != NULL && "This method is null");

    constexpr size_t count = sizeof...(Args);
    if constexpr (count > 0)
    {
        void* params[count] { args... };

        return reinterpret_cast<R>(API::il2cpp_runtime_invoke(method, obj, params, NULL));
    } else
    {
        return reinterpret_cast<R>(API::il2cpp_runtime_invoke(method, obj, NULL, NULL));
    }
}

struct Offset
{
    uint32_t il2cpp_value_box;
    uint32_t il2cpp_runtime_invoke;
    uint32_t il2cpp_class_get_method_from_name;
    uint32_t il2cpp_class_from_il2cpp_type;
    uint32_t il2cpp_type_get_object;
    uint32_t il2cpp_class_get_methods;
    uint32_t il2cpp_class_get_fields;
    uint32_t il2cpp_image_get_class;
    uint32_t il2cpp_domain_get;
    uint32_t il2cpp_thread_current;
    uint32_t il2cpp_thread_attach;
    uint32_t il2cpp_domain_get_assemblies;
    uint32_t il2cpp_init;
    uint32_t il2cpp_string_new;
    uint32_t il2cpp_object_new;
    uint32_t il2cpp_method_get_param_name;
    uint32_t il2cpp_array_new;
    uint32_t il2cpp_field_static_get_value;
    uint32_t il2cpp_thread_detach;
    uint32_t il2cpp_object_get_virtual_method;
    uint32_t il2cpp_field_static_set_value;
} Offset;

static std::atomic<uint8_t> bInitializedLoad = 0;
static std::atomic<uint8_t> s_InitializeGUI = 0;
static std::atomic<uint8_t> s_WaitingForLoad = 1;

static Il2CppDomain *s_domain = NULL;

uintptr_t libaddress = 0x0;

void *my_il2cpp_object_unbox(Il2CppObject *obj)
{
    void* val = (void*)(((char*)obj) + sizeof(Il2CppObject));

    return val;
}

void il2cpp_registry_api(uintptr_t address)
{
    API::il2cpp_object_unbox = &my_il2cpp_object_unbox;
    API::il2cpp_domain_get_assemblies      = (const Il2CppAssembly**(*)(const Il2CppDomain*, size_t *))              (address + Offset.il2cpp_domain_get_assemblies);
    API::il2cpp_thread_attach              = (Il2CppThread* (*)(Il2CppDomain *))                                     (address + Offset.il2cpp_thread_attach);
    API::il2cpp_thread_current             = (Il2CppThread* (*)())                                                   (address + Offset.il2cpp_thread_current);
    API::il2cpp_domain_get                 = (Il2CppDomain* (*)())                                                   (address + Offset.il2cpp_domain_get);
    API::il2cpp_image_get_class            = (const Il2CppClass*(*)(const Il2CppImage*, size_t))                     (address + Offset.il2cpp_image_get_class);
    API::il2cpp_class_get_fields           = (FieldInfo*(*)(Il2CppClass*, void**))                                   (address + Offset.il2cpp_class_get_fields);
    API::il2cpp_class_get_methods          = (const MethodInfo*(*)(Il2CppClass*, void**))                            (address + Offset.il2cpp_class_get_methods);
    API::il2cpp_type_get_object            = (Il2CppObject *(*)(const Il2CppType*))                                  (address + Offset.il2cpp_type_get_object);
    API::il2cpp_class_from_il2cpp_type     = (Il2CppClass*(*)(const Il2CppType*))                                    (address + Offset.il2cpp_class_from_il2cpp_type);
    API::il2cpp_class_get_method_from_name = (const MethodInfo*(*)(Il2CppClass*, const char*, int))                  (address + Offset.il2cpp_class_get_method_from_name);
    API::il2cpp_runtime_invoke             = (Il2CppObject*(*)(const MethodInfo*, void*, void**, Il2CppException**)) (address + Offset.il2cpp_runtime_invoke);
    API::il2cpp_value_box                  = (Il2CppObject*(*)(Il2CppClass*, void*))                                 (address + Offset.il2cpp_value_box);
    API::il2cpp_init                       = (void(*)(const char*))                                                  (address + Offset.il2cpp_init);
    API::il2cpp_string_new                 = (Il2CppString*(*)(const char*))                                         (address + Offset.il2cpp_string_new);
    API::il2cpp_object_new                 = (Il2CppObject*(*)(const Il2CppClass*))                                  (address + Offset.il2cpp_object_new);
    API::il2cpp_method_get_param_name      = (const char*(*)(const MethodInfo*, uint32_t))                           (address + Offset.il2cpp_method_get_param_name);
    API::il2cpp_array_new                  = ((Il2CppArray*(*)(Il2CppClass*, il2cpp_array_size_t))                   (address + Offset.il2cpp_array_new));
    API::il2cpp_field_static_get_value     = ((void(*)(FieldInfo*, void*))                                           (address + Offset.il2cpp_field_static_get_value));
    API::il2cpp_thread_detach              = ((void(*)(Il2CppThread*))                                               (address + Offset.il2cpp_thread_detach));

    API::il2cpp_object_get_virtual_method  = ((const MethodInfo*(*)(Il2CppObject*, const MethodInfo*))               (address + Offset.il2cpp_object_get_virtual_method));
    API::il2cpp_field_static_set_value     = ((void(*)(FieldInfo*, void*))                                           (address + Offset.il2cpp_field_static_set_value));
}

#include <string>
#include <vector>

std::string to_string(Il2CppString* str)
{
    if (!str) return "";

    std::string utf8;
    for (int i = 0; i < str->length; i++) {
        uint16_t c = str->chars[i];

        if (c < 0x80) {
            utf8 += (char)c;
        } else if (c < 0x800) {
            utf8 += (char)(0xC0 | (c >> 6));
            utf8 += (char)(0x80 | (c & 0x3F));
        } else {
            utf8 += (char)(0xE0 | (c >> 12));
            utf8 += (char)(0x80 | ((c >> 6) & 0x3F));
            utf8 += (char)(0x80 | (c & 0x3F));
        }
    }
    return utf8;
}

Il2CppThread* il2cpp_attach()
{
    s_domain = API::il2cpp_domain_get();
    if (s_domain == NULL)
        return nullptr;

    return API::il2cpp_thread_attach(s_domain);
}

void il2cpp_detach(Il2CppThread* thread)
{
    API::il2cpp_thread_detach(thread);
}

static std::unordered_map<std::string, int> s_WeaponMap;

/*
 Rocket; // 0x0
 Grenade; // 0x0
 Dynamit; // 0x0
 Bannan; // 0x0
 Beer02; // 0x0
 Cash; // 0x0
 ChickenMeat; // 0x0
 Pizza; // 0x0
 SnowBall; // 0x0
 RocketPoint; // 0x0
 RockItem; // 0x0
 ChickenGrenade; // 0x0
 Kunai; // 0x0
 DanceGrenade; // 0x0
 Bolt_Stalker; // 0x0
 WW2_Grenade; // 0x0
 Smock; // 0x0
 Flash; // 0x0
 */
typedef struct WeaponExplossionSettings
{
    std::string name;
    Vector3 radius;
    Vector3 force;
    Vector3 damage;
} WeaponExplossionSettings;

static WeaponExplossionSettings s_WeaponExplossionSettingsList[2] = {
    {
        WeaponExplossionSettings{"Rocket", {0.0f, 0.0f, 960.0f}, {0.0f, 0.0f, 512000.0f}, Vector3{1.0f, 0.0f, 2.0f}},
    },
    {
        WeaponExplossionSettings{"Rocket", {0.0f, 0.0f, 960.0f}, {0.0f, 0.0f, 512000.0f}, Vector3{1.0f, 0.0f, 2.0f}},
    }
};

// class
static Il2CppClass* Vector3_class = NULL;
static Il2CppClass* String_class = NULL;
static Il2CppClass* Single_class = NULL;
static Il2CppClass* Object_class = NULL;
static Il2CppClass* Int32 = NULL;
static Il2CppClass* Int16 = NULL;
static Il2CppClass* Byte = NULL;


static Il2CppClass* ObscuredShort_class = NULL;

// SceneManager
const MethodInfo* SceneManager_GetActiveScene = NULL;
const MethodInfo* SceneManager_LoadScene = NULL;

// Resources
const MethodInfo* Resources_FindObjectsOfTypeAll = NULL;
const MethodInfo* Resources_Load = NULL;

// Object
static const MethodInfo* Object_FindObjectsOfType = NULL;
static const MethodInfo* Object_Instantiate = NULL;
static const MethodInfo* Object_DestroyImmediate = NULL;
static const MethodInfo* Object_Destroy = NULL;

// Component
static const MethodInfo* Component_get_gameObject = NULL;
static const MethodInfo* Component_get_transform = NULL;
static const MethodInfo* Component_GetComponent = NULL;

// Transform
static const MethodInfo* Transform_set_position = NULL;
static const MethodInfo* Transform_get_position = NULL;
static const MethodInfo* Transform_set_rotation = NULL;

// GameObject
static const MethodInfo* GameObject_GetComponent = NULL;

// PhotonNetwork
static const MethodInfo* PhotonNetwork_get_CurrentRoom = NULL;
static const MethodInfo* PhotonNetwork_get_LocalPlayer = NULL;
static const MethodInfo* PhotonNetwork_get_PlayerList = NULL;
static const MethodInfo* PhotonNetwork_Instantiate = NULL;
static const MethodInfo* PhotonNetwork_get_InRoom = NULL;
static const MethodInfo* PhotonNetwork_RaiseEventInternal = NULL;

// PhotonView
static void (*PhotonView_RPC)(uintptr_t, Il2CppString*, Il2CppObject*, Il2CppArray*);

// bl_PlayerCanvas
static const MethodInfo* bl_PlayerCanvas_get_Instance = NULL;
static const MethodInfo* bl_PlayerCanvas_OnChangeWeapon = NULL;

// Type
const MethodInfo* Type_GetType = NULL;

// Hashtable
const MethodInfo* Hashtable_set_Item = NULL;
const MethodInfo* Hashtable_get_Item = NULL;
const MethodInfo* Hashtable_ToString = NULL;

// Player
const MethodInfo* Player_SetCustomProperties = NULL;

// DirectMethod
void (*ObscuredString_ObscuredString)(uintptr_t, Il2CppString*);

void (*ObscuredFloat_ObscuredFloat)(uintptr_t, float);

void (*ObscuredInt_ObscuredInt)(uintptr_t, int);

void (*ObscuredBool_ObscuredBool)(uintptr_t, bool);

static FieldInfo* RaiseEventOptions_Default = NULL;
static FieldInfo* SendOptions_SendReliable = NULL;

static Il2CppClass* Hashtable = NULL;

static std::string s_SelectedWeaponName = "AK-47";
static int s_SelectedWeaponID = 2;

static uintptr_t s_PlayerNetworkLocalPlayer = 0x0;

static std::vector<uintptr_t> s_PlayersList;
static std::vector<uintptr_t> s_VehicleList;

template <typename T>
static Il2CppObject* value_box(Il2CppClass*klass, T value)
{
    return il2cpp_value_box(klass, &value);
}

// (System.Byte)0=(System.String)PlayerNetwork4,
// (System.Byte)1=(UnityEngine.Vector3)(114.14, 2.29, 32.82),
// (System.Byte)4=(System.Int32[])System.Int32[],
// (System.Byte)5=(System.Object[])System.Object[],
// (System.Byte)6=(System.Int32)622792365,
// (System.Byte)7=(System.Int32)26403


void SetInstantiateHashtable(Il2CppObject* hashtable, uint8_t key, Il2CppObject* value)
{
    invoke<Il2CppObject*>(Hashtable_set_Item, hashtable, API::il2cpp_value_box(Byte, &key), value);
}

/*
static bool MyInstantiate(const char* prefabName, Vector3 position, std::vector<int> targets)
{
    Il2CppObject* localPlayer = invoke<Il2CppObject*>(PhotonNetwork_get_LocalPlayer, NULL);

    int viewID = ((int(*)(int))(libaddress + 0x3355364))(*(int*)((uintptr_t)localPlayer + 0xc));

    int time = ((int(*)(void))(libaddress + 0x3353140))();

    auto eventData = il2cpp_object_new(Hashtable);
    SetInstantiateHashtable(eventData, 0, (Il2CppObject*)il2cpp_string_new(prefabName));
    SetInstantiateHashtable(eventData, 1, (Il2CppObject*)il2cpp_value_box(Vector3_class, &position));
    SetInstantiateHashtable(eventData, 4, (Il2CppObject*)il2cpp_array_new(Int32, 0));
    SetInstantiateHashtable(eventData, 5, (Il2CppObject*)il2cpp_array_new(Object_class, 0));
    SetInstantiateHashtable(eventData, 6, (Il2CppObject*)il2cpp_value_box(Int32, &time));
    SetInstantiateHashtable(eventData, 7, (Il2CppObject*)il2cpp_value_box(Int32, &viewID));

    auto RaiseEventOptions = lib::il2cpp_find_class("Photon.Realtime", "RaiseEventOptions");

    Il2CppObject* raiseEventOptions;
    il2cpp_field_static_get_value(RaiseEventOptions_Default, &raiseEventOptions);

    // auto raiseEventOptions = il2cpp_object_new(RaiseEventOptions);
    // ((void (*)(Il2CppObject*))(libaddress + 0x3340998))(raiseEventOptions);

    // EventCaching
    *(uint8_t*)((uintptr_t)raiseEventOptions + 0x8) = 5;

    // ReceiverGroup
    *(uint8_t*)((uintptr_t)raiseEventOptions + 0x10) = 0;

    {
        auto TargetActors = (Il2CppArraySize*)il2cpp_array_new(Int32, targets.size());
        *(Il2CppObject**)((uintptr_t)raiseEventOptions + 0xc) = TargetActors;

        int32_t* objs = (int32_t*)TargetActors->vector;
        for (size_t i=0;i<targets.size();i++)
            objs[i] = targets[i];
    }

    SendOptions options;
    il2cpp_field_static_get_value(SendOptions_SendReliable, &options);

    auto SendOptions_Class = lib::il2cpp_find_class("ExitGames.Client.Photon", "SendOptions");
    Il2CppObject* sendOptionsBoxed = il2cpp_value_box(SendOptions_Class, &options);

    auto eventCode = value_box(Byte, (uint8_t)202);

    auto result = invoke<Il2CppObject*>(PhotonNetwork_RaiseEventInternal, NULL, eventCode, eventData, raiseEventOptions, sendOptionsBoxed);

    return *(bool*)il2cpp_object_unbox(result);
}
*/

struct Menu
{
    struct Game
    {
        bool bVipAccount = true;
        bool bAntiKicked = true;
        bool bUnlockRoom = true;
        bool bAdminAccount = false;
    } Game;

    struct Player
    {
        bool bGodMod = false;
        bool bGhostMode = false;
        bool bGhostModeChange = false;
        int skinID = 0;
        float speed;
    } Player;

    struct Weapon
    {
        bool bInfinityBullet = false;
        bool bFireRate = false;
        bool bHitKill = false;
        bool bAimBot = false;
        float fov = 0.20f;
        float fovMissile = 1.0f;
    } Weapon;

    struct AntiCheat
    {
        bool bAllPlayers = true;
        bool bSpammerChat = true;
        bool bSpammerProps = true;
        bool bCloseConnection = true;
        bool bAutoCrashCheater = true;
        bool bAimKill = true;
        bool bSkin = true;
    } AntiCheat;

    struct esp
    {
        bool line = true;
        bool target = true;
    } esp;

    struct enemy
    {
        float radius = 0.0f;
        bool bAimKill = false;
        bool bLockPlayerInChair = false;
    } enemy;

    struct tank
    {
        bool bInfinityBullet = false;
        bool bFireRate = false;
    } tank;
} Menu;

static void MenuWeapon()
{
    if (ImGui::BeginCombo("Weapon selector", s_SelectedWeaponName.c_str()))
    {
        for (auto const& [name, id] : s_WeaponMap)
        {
            const bool is_selected = (s_SelectedWeaponName == name);
            if (ImGui::Selectable(name.c_str(), is_selected))
            {
                s_SelectedWeaponName = name;
                s_SelectedWeaponID = id;

                auto instance = invoke<Il2CppObject*>(bl_PlayerCanvas_get_Instance, NULL);
                if (instance != NULL)
                {
                    ((void (*)(Il2CppObject*, int))(bl_PlayerCanvas_OnChangeWeapon->methodPointer))(instance, id);
                    // invoke<Il2CppObject*>(bl_PlayerCanvas_OnChangeWeapon, instance, il2cpp_value_box(Int32, &s_SelectedWeaponID));
                }
            }

            if (is_selected)
            {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }

    if (ImGui::TreeNode("Send explosion"))
    {
        auto& explosion = s_WeaponExplossionSettingsList[0];
        ImGui::PushID(&explosion);
        if (ImGui::TreeNode(explosion.name.c_str()))
        {
            ImGui::SliderFloat("Force", &explosion.force.X, explosion.force.Y, explosion.force.Z);
            ImGui::SliderFloat("Radius", &explosion.radius.X, explosion.radius.Y, explosion.radius.Z);

            float percentage = explosion.damage.X * 50.0f;
            if (ImGui::SliderFloat("Damage", &percentage, 0.0f, 100.0f, "%.0f%%"))
                explosion.damage.X = percentage / 50.0f;

            ImGui::TreePop();
        }
        ImGui::TreePop();
        ImGui::PopID();
    }

    if (ImGui::TreeNode("Receive explosion"))
    {
        auto& explosion = s_WeaponExplossionSettingsList[1];
        ImGui::PushID(&explosion);
        if (ImGui::TreeNode(explosion.name.c_str()))
        {
            ImGui::SliderFloat("Force", &explosion.force.X, explosion.force.Y, explosion.force.Z);
            ImGui::SliderFloat("Radius", &explosion.radius.X, explosion.radius.Y, explosion.radius.Z);

            float percentage = explosion.damage.X * 50.0f;
            if (ImGui::SliderFloat("Damage", &percentage, 0.0f, 100.0f, "%.0f%%"))
                explosion.damage.X = percentage / 50.0f;
            ImGui::TreePop();
        }
        ImGui::TreePop();
        ImGui::PopID();
    }

    ImGui::Checkbox("Infinity bullet", &Menu.Weapon.bInfinityBullet);
    ImGui::Checkbox("Firerate", &Menu.Weapon.bFireRate);
    ImGui::Checkbox("Hit Kill v4", &Menu.Weapon.bHitKill);

    ImGui::Checkbox("Aim Bot", &Menu.Weapon.bAimBot);

    ImGui::SliderFloat("Fov", &Menu.Weapon.fov, 0.0f, 1.0f);
    ImGui::SliderFloat("Fov Missile", &Menu.Weapon.fovMissile, 0.0f, 10.0f);
}

static const MethodInfo* Room_SetCustomProperties = NULL;

static void SetCurrentRoomHost(uintptr_t player)
{
    Il2CppObject* room = invoke<Il2CppObject*>(PhotonNetwork_get_CurrentRoom, NULL);
    if (room == NULL)
        return;

    Il2CppObject* hashtable = *(Il2CppObject**)(player + 0x20);

    Il2CppString* deviceUniqueIdentifier = invoke<Il2CppString*>(Hashtable_get_Item, hashtable, API::il2cpp_string_new("a"));

    Il2CppObject* customProperties = API::il2cpp_object_new(Hashtable);
    if (deviceUniqueIdentifier != NULL)
    {
        LOGI("Host: %s", to_string(deviceUniqueIdentifier).c_str());

        invoke<Il2CppObject*>(Hashtable_set_Item, customProperties, API::il2cpp_string_new("h"), deviceUniqueIdentifier);
    }

    Il2CppObject* empty = nullptr;

    auto SetCustomProperties = API::il2cpp_object_get_virtual_method(room, Room_SetCustomProperties);
    if (SetCustomProperties != NULL)
        invoke<Il2CppObject*>(SetCustomProperties, room, customProperties, empty, empty);
}

static const MethodInfo* BaseManager_OnSpawnPlayer = NULL;

static void CrashGame()
{
    Quaternion rotation = {0.0f, 0.0f, 0.0f, 0.0f};
    Vector3 position = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    uint8_t group = 0;

    for (int i=0;i<300;i++)
    {
        Il2CppObject* object = ((Il2CppObject*(*)(Il2CppString*, Vector3, Quaternion, uint8_t, Il2CppObject*))(PhotonNetwork_Instantiate->methodPointer))(
                API::il2cpp_string_new("PlayerNetwork4"),
                position,
                rotation,
                group,
                NULL
                );

        invoke<Il2CppObject*>(Object_DestroyImmediate, NULL, object);
    }

    auto PlayerNetwork_Type = invoke<Il2CppObject*>(Type_GetType, NULL, API::il2cpp_string_new("PlayerNetwork, Assembly-CSharp"));
    if (PlayerNetwork_Type != NULL)
    {
        Il2CppArraySize* objects = invoke<Il2CppArraySize*>(Object_FindObjectsOfType, NULL, PlayerNetwork_Type);

        for (size_t i=0;i<objects->max_length;i++)
        {
            Il2CppObject* object = (Il2CppObject*)objects->vector[i];
            if (!((bool(*)(Il2CppObject*))(libaddress + 0x3d4f838))(object))
                continue;

            uintptr_t PhotonView = *(uintptr_t*)((uintptr_t)object + 0x10);
            if (!(*(bool*)(PhotonView + 0x40)))
                continue;

            invoke<Il2CppObject*>(Object_Destroy, NULL, object);
        }
    }

    auto BaseManager = ((Il2CppObject*(*)(void))(libaddress + 0x116d1dc))();
    if (BaseManager != NULL)
    {
        auto OnSpawnPlayer = API::il2cpp_object_get_virtual_method(BaseManager, BaseManager_OnSpawnPlayer);
        if (OnSpawnPlayer != NULL)
        {
            invoke<Il2CppObject*>(OnSpawnPlayer, BaseManager);
        }
    }
}


void (*CryptoInt3_CryptoInt3)(uintptr_t, int);
void (*CryptoInt_CryptoInt)(uintptr_t, int);
void (*CryptoFloat_CryptoFloat)(uintptr_t, float);
void (*CryptoBool_CryptoBool)(uintptr_t, bool);

static void SetEnableItemInCatalog(uintptr_t bl_CatalogData)
{
    List* m_ItemData = *(List**)(bl_CatalogData + 0x1c);
    if (m_ItemData == NULL)
        return;

    for (int32_t i=0;i<m_ItemData->size;i++)
    {
        uintptr_t SpawnItemData = (uintptr_t)m_ItemData->items->vector[i];

        CryptoBool_CryptoBool(SpawnItemData + 0x13, false);
        CryptoBool_CryptoBool(SpawnItemData + 0x24, false);

        ObscuredBool_ObscuredBool(SpawnItemData + 0x18, false);
    }
}

static void SetEnableCatalog(uintptr_t catalog)
{
    List* CatalogList = *(List**)(catalog + 0x10);

    for (int32_t i=0;i<CatalogList->size;i++)
    {
        uintptr_t bl_CatalogData = (uintptr_t)CatalogList->items->vector[i];

        CryptoBool_CryptoBool(bl_CatalogData + 0x34, false);

        SetEnableItemInCatalog(bl_CatalogData);
    }
}

static void UnlockAllCatalogItens()
{
    uintptr_t bl_PlayerCanvas = ((uintptr_t(*)(void))(libaddress + 0x1afe020))();
    if (bl_PlayerCanvas)
    {
        uintptr_t m_PropsUI = *(uintptr_t*)(bl_PlayerCanvas + 0x12c);
        if (m_PropsUI)
        {
            uintptr_t bl_AllCatalogData = *(uintptr_t*)(m_PropsUI + 0x50);
            if (bl_AllCatalogData)
            {
                SetEnableCatalog(*(uintptr_t*)(bl_AllCatalogData + 0x10));
                SetEnableCatalog(*(uintptr_t*)(bl_AllCatalogData + 0x14));
                SetEnableCatalog(*(uintptr_t*)(bl_AllCatalogData + 0x18));
                SetEnableCatalog(*(uintptr_t*)(bl_AllCatalogData + 0x1c));
            }
        }
    }
}

static void SetPlayerHashtable(Il2CppObject* player, Il2CppObject* hashtable)
{
    ((bool(*)(Il2CppObject*, Il2CppObject*, uintptr_t, uintptr_t))(libaddress + 0x3331070))(player, hashtable, 0, 0);
}

static void SetPlayerSkin(Il2CppObject* player, int16_t skinID)
{
    Il2CppObject* hashtable = *(Il2CppObject**)((uintptr_t)player + 0x20);

    ((void(*)(Il2CppObject*, Il2CppString*, Il2CppObject*))(libaddress + 0x32d8b70))(hashtable, API::il2cpp_string_new("pPs"), API::il2cpp_value_box(Int16, &skinID));

    SetPlayerHashtable(player, hashtable);
}

static int s_EnemySkinID = 0, s_LastEnemySkinID = 0, s_TargetCrash = -1;

static float TickPerFrame = 1.0f;
static int FrameRate = 120;
static void MenuGame()
{
    auto avail = ImGui::GetContentRegionAvail();
    if (ImGui::SliderFloat("Ticks", &TickPerFrame, 1.0f, 10.0f))
        ((void (*)(float))(libaddress + 0x3d55924))(TickPerFrame);

    if (ImGui::SliderInt("Frame Rate", &FrameRate, -1, 120))
        ((void (*)(int))(libaddress + 0x3cef728))(FrameRate);

    ImGui::SeparatorText("Account");
    if (ImGui::Button("Unlock all features"))
    {
        auto bl_ItemBuy_Type = invoke<Il2CppObject*>(Type_GetType, NULL, API::il2cpp_string_new("bl_ItemBuy, Assembly-CSharp"));
        if (bl_ItemBuy_Type != NULL)
        {
            Il2CppArraySize* objects = ((Il2CppArraySize*(*)(Il2CppObject*, bool))(libaddress + 0x3d508c0))(bl_ItemBuy_Type, true);

            LOGI("Count: %d", objects->max_length);

            for (size_t i=0;i<objects->max_length;i++)
            {
                uintptr_t bl_ItemBuy = (uintptr_t)objects->vector[i];
                if (!bl_ItemBuy)
                    continue;

                ObscuredInt_ObscuredInt(bl_ItemBuy + 0x34, 0);

                ObscuredBool_ObscuredBool(bl_ItemBuy + 0x54, true);
            }
        }
    }
    
    if (ImGui::Checkbox("Vip account", &Menu.Game.bVipAccount))
    {
        Il2CppObject* localPlayer = invoke<Il2CppObject*>(PhotonNetwork_get_LocalPlayer, NULL);
        if (localPlayer != NULL)
        {
            Il2CppObject* hashtable = *(Il2CppObject**)((uintptr_t)localPlayer + 0x20);
            invoke<Il2CppObject*>(Hashtable_set_Item, hashtable, API::il2cpp_string_new("s"), API::il2cpp_value_box(Byte, &Menu.Game.bVipAccount));

            SetPlayerHashtable(localPlayer, hashtable);
        }
    }

    ImGui::SeparatorText("Room");
    ImGui::Checkbox("Unlock all room", &Menu.Game.bUnlockRoom);
    ImGui::Checkbox("Anti Kicked", &Menu.Game.bAntiKicked);
    if (ImGui::Button("Crash game v5", ImVec2(avail.x, 0.0f)))
    {
        s_TargetCrash = -2;
        CrashGame();
        s_TargetCrash = -1;
    }

    if (ImGui::Button("Hijack Room v2.2", ImVec2(avail.x, 0.0f)))
    {
        Il2CppObject* localPlayer = invoke<Il2CppObject*>(PhotonNetwork_get_LocalPlayer, NULL);
        if (localPlayer != NULL)
            SetCurrentRoomHost((uintptr_t)localPlayer);
    }

    auto buttonsize = ImVec2(avail.x, 0.0f);

    ImGui::SeparatorText("Props");
    if (ImGui::Button("Destroy All Vehicle", buttonsize))
    {
        for (auto& Transport : s_VehicleList)
        {
            uintptr_t pvCache = *(uintptr_t*)(Transport + 0x10);

            auto transform = invoke<Il2CppObject*>(Component_get_transform, (Il2CppObject*)Transport);

            auto position = invoke<Il2CppObject*>(Transform_get_position, transform);

            auto arr = (Il2CppArraySize*)API::il2cpp_array_new(Object_class, 2);

            float value = 9000.0f;

            Il2CppObject** parameters = (Il2CppObject**)arr->vector;
            parameters[0] = API::il2cpp_value_box(Single_class, &value);
            parameters[1] = position;

            PhotonView_RPC(pvCache, API::il2cpp_string_new("RPCTakeDamage"), 0, arr);
        }
    }

    if (ImGui::Button("Remove All Props", buttonsize))
    {
        Il2CppArraySize* items = ((Il2CppArraySize*(*)(Il2CppString*))(libaddress + 0x3d4ab14))(API::il2cpp_string_new("Item"));

        Il2CppObject** vector = (Il2CppObject**)items->vector;
        for (size_t i=0;i<items->max_length;i++)
        {
            Il2CppObject* gameObject = vector[i];

            invoke<Il2CppObject*>(Object_Destroy, NULL, gameObject);
        }
    }
}

// ===================== Патч сырых байт в памяти =====================
// Аналог функций Patch()/Restore() из GameGuardian-скрипта: записывает
// несколько байт по абсолютному адресу (libaddress + offset) и умеет
// вернуть оригинальные байты обратно.

struct BytePatch
{
    uintptr_t address = 0;
    std::vector<uint8_t> original;
    bool applied = false;
};

static bool PatchMemory(uintptr_t address, const uint8_t* bytes, size_t size, BytePatch& out)
{
    if (!address)
        return false;

    long pageSize = sysconf(_SC_PAGESIZE);
    uintptr_t pageStart = address & ~(uintptr_t)(pageSize - 1);
    size_t protectLen = (address + size) - pageStart;

    if (mprotect((void*)pageStart, protectLen, PROT_READ | PROT_WRITE | PROT_EXEC) != 0)
        return false;

    if (!out.applied)
    {
        // Сохраняем оригинал только один раз, чтобы Restore() не затёр
        // уже пропатченные байты как "оригинальные".
        out.original.assign((uint8_t*)address, (uint8_t*)address + size);
        out.address = address;
    }

    memcpy((void*)address, bytes, size);
    out.applied = true;
    return true;
}

static void RestoreMemory(BytePatch& patch)
{
    if (!patch.applied || !patch.address)
        return;

    long pageSize = sysconf(_SC_PAGESIZE);
    uintptr_t pageStart = patch.address & ~(uintptr_t)(pageSize - 1);
    size_t protectLen = (patch.address + patch.original.size()) - pageStart;

    mprotect((void*)pageStart, protectLen, PROT_READ | PROT_WRITE | PROT_EXEC);
    memcpy((void*)patch.address, patch.original.data(), patch.original.size());
    patch.applied = false;
}

// ===================== Infinite Jump (из Lua: InfJump) =====================
// В оригинале: Patch("il2cpp", 0x1C66B5C, "0100A0E31EFF2FE1")
// Это 8 байт = две ARM-инструкции: MOV R0, #1 ; BX LR — функция
// get_isGrounded у CharacterController начинает всегда возвращать true.
//
// ВАЖНО: офсет 0x1C66B5C взят из конкретного дампа версии игры (в Lua
// написано "dump 1_7_82"). Под твою текущую версию libil2cpp.so он,
// скорее всего, другой — найди актуальный тем же способом, каким ищутся
// остальные офсеты в этом файле (pattern scan), и подставь сюда.
constexpr uintptr_t Offset_InfJump = 0x1C66B5C;

static BytePatch s_InfJumpPatch;
static bool s_InfJumpEnabled = false;

static void ToggleInfJump(bool enable)
{
    if (!libaddress)
        return;

    static const uint8_t patchBytes[8] = { 0x01, 0x00, 0xA0, 0xE3, 0x1E, 0xFF, 0x2F, 0xE1 };

    if (enable)
        PatchMemory(libaddress + Offset_InfJump, patchBytes, sizeof(patchBytes), s_InfJumpPatch);
    else
        RestoreMemory(s_InfJumpPatch);

    s_InfJumpEnabled = enable;
}

// ===================== GodMode / Car GodMode / GodMode NPC =====================
// Из Lua: God()/CarGod()/GodNPC(). Делают функции получения урона
// пустыми (IGNORE = NOP ; BX LR) — функция вызывается, но ничего не
// делает, урон не применяется. То же самое по смыслу, что уже есть
// "God Mode v3.6" выше, только через прямой патч байт, а не invoke().
//
// Как и для InfJump — офсеты ниже из чужого дампа, под свою версию
// игры их нужно переснять через pattern scan.
constexpr uintptr_t Offset_GodMode1    = 0x149CF24;
constexpr uintptr_t Offset_GodMode2    = 0x1499724;
constexpr uintptr_t Offset_CarGodMode  = 0x16D0710;
constexpr uintptr_t Offset_GodModeNPC1 = 0x12ECA14;
constexpr uintptr_t Offset_GodModeNPC2 = 0x13E90D0;

static const uint8_t PatchBytes_Ignore[8] = { 0x00, 0xF0, 0x20, 0xE3, 0x1E, 0xFF, 0x2F, 0xE1 }; // NOP ; BX LR
static const uint8_t PatchBytes_True[8]   = { 0x01, 0x00, 0xA0, 0xE3, 0x1E, 0xFF, 0x2F, 0xE1 }; // MOV R0,#1 ; BX LR

static BytePatch s_GodMode1Patch, s_GodMode2Patch;
static BytePatch s_CarGodModePatch;
static BytePatch s_GodModeNPC1Patch, s_GodModeNPC2Patch;

static bool s_GodModePatchEnabled = false;
static bool s_CarGodModeEnabled = false;
static bool s_GodModeNPCEnabled = false;

static void ToggleGodModePatch(bool enable)
{
    if (!libaddress)
        return;

    if (enable)
    {
        PatchMemory(libaddress + Offset_GodMode1, PatchBytes_Ignore, sizeof(PatchBytes_Ignore), s_GodMode1Patch);
        PatchMemory(libaddress + Offset_GodMode2, PatchBytes_Ignore, sizeof(PatchBytes_Ignore), s_GodMode2Patch);
    }
    else
    {
        RestoreMemory(s_GodMode1Patch);
        RestoreMemory(s_GodMode2Patch);
    }
    s_GodModePatchEnabled = enable;
}

static void ToggleCarGodMode(bool enable)
{
    if (!libaddress)
        return;

    if (enable)
        PatchMemory(libaddress + Offset_CarGodMode, PatchBytes_True, sizeof(PatchBytes_True), s_CarGodModePatch);
    else
        RestoreMemory(s_CarGodModePatch);

    s_CarGodModeEnabled = enable;
}

// Неуязвимость от урона, который наносят AI/NPC (RPCTakeDamage /
// RPCTakeDamageAI в комментариях Lua) — на других игроков не влияет.
static void ToggleGodModeNPC(bool enable)
{
    if (!libaddress)
        return;

    if (enable)
    {
        PatchMemory(libaddress + Offset_GodModeNPC1, PatchBytes_Ignore, sizeof(PatchBytes_Ignore), s_GodModeNPC1Patch);
        PatchMemory(libaddress + Offset_GodModeNPC2, PatchBytes_Ignore, sizeof(PatchBytes_Ignore), s_GodModeNPC2Patch);
    }
    else
    {
        RestoreMemory(s_GodModeNPC1Patch);
        RestoreMemory(s_GodModeNPC2Patch);
    }
    s_GodModeNPCEnabled = enable;
}

static void MenuPlayer()
{
    auto avail = ImGui::GetContentRegionAvail();
    if (ImGui::Button("Test"))
    {
        Il2CppArraySize* items = ((Il2CppArraySize*(*)(Il2CppString*))(libaddress + 0x3d4ab14))(API::il2cpp_string_new("Item"));

        Il2CppObject** vector = (Il2CppObject**)items->vector;
        for (size_t i=0;i<items->max_length;i++)
        {
            Il2CppObject* gameObject = vector[i];

            invoke<Il2CppObject*>(Object_Destroy, NULL, gameObject);
        }

        /*
        uintptr_t bl_Shop = ((uintptr_t(*)(void))(libaddress + 0x18d177c))();
        if (bl_Shop)
        {
            uintptr_t m_ResourcesPlayerSkin = *(uintptr_t*)(bl_Shop + 0x19c);
            if (m_ResourcesPlayerSkin)
            {
                List* m_PlayerSkins = *(List**)(m_ResourcesPlayerSkin + 0x10);

                LOGI("Skins: %d", m_PlayerSkins->size);

                Il2CppObject** vector = (Il2CppObject**)m_PlayerSkins->items->vector;
                for (size_t i=0;i<m_PlayerSkins->size;i++)
                {
                    Il2CppObject* PlayerSkins = vector[i];

                    Il2CppString* nameID = *(Il2CppString**)((uintptr_t)PlayerSkins + 0x8);

                    int numberID = *(int*)((uintptr_t)PlayerSkins + 0x14);

                    CryptoBool_CryptoBool((uintptr_t)PlayerSkins + 0x21, true);
                    *(Il2CppString**)((uintptr_t)PlayerSkins + 0x28) = il2cpp_string_new("");

                    // *(int*)((uintptr_t)PlayerSkins + 0x2c) = 0;

                    LOGI("Name: %s, %d", nameID != NULL ? to_string(nameID).c_str() : "null", numberID);
                }
            }
        }
        */

        /* Work but don't can set
        uintptr_t instance = ((uintptr_t(*)(void))(libaddress + 0x1afe020))();
        if (instance)
        {
            // ((void(*)(uintptr_t, bool))(libaddress + 0x1b00960))(instance, true);

            uintptr_t m_PlayerSkinPanel = *(uintptr_t*)(instance + 0x158);

            ((void(*)(uintptr_t, uintptr_t))(libaddress + 0x1b04fb8))(instance, m_PlayerSkinPanel);

            m_PlayerSkinPanel = *(uintptr_t*)(instance + 0x160);
            ((void(*)(uintptr_t, uintptr_t))(libaddress + 0x1b04fb8))(instance, m_PlayerSkinPanel);

            m_PlayerSkinPanel = *(uintptr_t*)(instance + 0x15c);
            ((void(*)(uintptr_t, uintptr_t))(libaddress + 0x1b04fb8))(instance, m_PlayerSkinPanel);
            m_PlayerSkinPanel = *(uintptr_t*)(instance + 0x15c);
            ((void(*)(uintptr_t, uintptr_t))(libaddress + 0x1b04fb8))(instance, m_PlayerSkinPanel);
        }
        */
    }

    if (s_PlayerNetworkLocalPlayer && ImGui::Checkbox("God Mode v3.6", &Menu.Player.bGodMod))
    {
        auto PlayerHealth_Type = invoke<Il2CppObject*>(Type_GetType, NULL, API::il2cpp_string_new("PlayerHealth, Assembly-CSharp"));

        auto gameObject = invoke<Il2CppObject*>(Component_get_gameObject, (Il2CppObject*)s_PlayerNetworkLocalPlayer);

        auto PlayerHealth = invoke<Il2CppObject*>(GameObject_GetComponent, gameObject, PlayerHealth_Type);
        if (PlayerHealth != NULL)
        {
            ObscuredBool_ObscuredBool((uintptr_t)PlayerHealth + 0x50, !Menu.Player.bGodMod);
            // LOGI("God<ode: %s", (Menu.Player.bGodMod ? ""))
            // ((void(*)(Il2CppObject*, bool))(libaddress + 0x3d45b44))(PlayerHealth, Menu.Player.bGodMod);
        }
    }

    if (ImGui::Checkbox("Ghost Mode v2", &Menu.Player.bGhostMode))
        Menu.Player.bGhostModeChange = true;

    if (ImGui::Checkbox("Infinite Jump", &s_InfJumpEnabled))
        ToggleInfJump(s_InfJumpEnabled);

    if (ImGui::Checkbox("God Mode (patch)", &s_GodModePatchEnabled))
        ToggleGodModePatch(s_GodModePatchEnabled);

    if (ImGui::Checkbox("God Mode NPC", &s_GodModeNPCEnabled))
        ToggleGodModeNPC(s_GodModeNPCEnabled);

    if (ImGui::InputInt("Skin ID v2", &Menu.Player.skinID))
    {
        Il2CppObject* localPlayer = invoke<Il2CppObject*>(PhotonNetwork_get_LocalPlayer, NULL);
        if (localPlayer != NULL)
            SetPlayerSkin(localPlayer, static_cast<int16_t>(Menu.Player.skinID));

        uintptr_t BaseManager = ((uintptr_t(*)(void))(libaddress + 0x116d1dc))();
        if (BaseManager)
            ObscuredInt_ObscuredInt(BaseManager + 0x54, Menu.Player.skinID);
    }

    ImGui::SliderFloat("Speed", &Menu.Player.speed, 0.0f, 500.0f);
}

static long long getTimestamp()
{
    auto agora = std::chrono::system_clock::now();
    return std::chrono::duration_cast<std::chrono::seconds>(
        agora.time_since_epoch()
    ).count();
}


struct ObscuredShort 
{
	int16_t currentCryptoKey; // 0x8
	int16_t hiddenValue; // 0xa
	bool inited; // 0xc
	int16_t fakeValue; // 0xe
	bool fakeValueActive; // 0x10
};

static void MenuEnemy()
{
    auto avail = ImGui::GetContentRegionAvail();
    /*
    ApiEndpoint: /Client/ExecuteCloudScript
    FullURL: https://DCA21.playfabapi.com/Client/ExecuteCloudScript?sdk=UnitySDK-2.69.190625
    JsonResponse: {"code":200,"status":"OK","data":{"FunctionName":"AddCurrencyMoney","Revision":334,"FunctionResult":{"msValue":"Give"},"Logs":[],"ExecutionTimeSeconds":0.0676837,"ProcessorTimeSeconds":0.001691,"MemoryConsumedBytes":3256,"APIRequestsIssued":3,"HttpRequestsIssued":0}}
    */

    if (ImGui::TreeNode("Target Crash (V0.2)"))
    {
        Il2CppObject* inRoom = invoke<Il2CppObject*>(PhotonNetwork_get_InRoom, NULL);

        if (*(bool *)(API::il2cpp_object_unbox(inRoom)))
        {
            for (auto& player : s_PlayersList)
            {
                uintptr_t PlayerNetwork = *(uintptr_t*)(player + 0x14);

                uintptr_t PhotonView = *(uintptr_t*)(PlayerNetwork + 0x58);

                uintptr_t Owner = *(uintptr_t*)(PhotonView + 0x50);

                std::string nickName = to_string(*(Il2CppString**)((uintptr_t)Owner + 0x14));

                int actorNumber = *(int*)((uintptr_t)Owner + 0xc);

                ImGui::PushID(player);

                if (ImGui::Button("Crash"))
                {
                    s_TargetCrash = actorNumber;
                    CrashGame();
                    s_TargetCrash = -1;
                }

                ImGui::SameLine();

                ImGui::Text("%s", nickName.c_str());

                ImGui::PopID();
            }
        }

        ImGui::TreePop();
    }

    ImGui::SliderFloat("Radius damage", &Menu.enemy.radius, 0.0f, 10.0f);

    ImGui::InputInt("Player Skin", &s_EnemySkinID);
    if (s_EnemySkinID != s_LastEnemySkinID)
    {
        if (ImGui::Button("Change", ImVec2(avail.x, 0.0f)))
        {
            Il2CppArraySize* players = invoke<Il2CppArraySize*>(PhotonNetwork_get_PlayerList, NULL);

            Il2CppObject** vector = (Il2CppObject**)players->vector;
            for (size_t i=0;i<players->max_length;i++)
            {
                Il2CppObject* player = vector[i];
                if (*(bool*)((uintptr_t)player + 0x10))
                    continue;

                SetPlayerSkin(player, static_cast<int16_t>(s_EnemySkinID));
            }

            s_LastEnemySkinID = s_EnemySkinID;
        }
    }

    ImGui::Checkbox("Aim Kill", &Menu.enemy.bAimKill);
    ImGui::Checkbox("Lock Player In Chair", &Menu.enemy.bLockPlayerInChair);
}

static void MenuEsp()
{
    ImGui::Checkbox("Line", &Menu.esp.line);
    ImGui::Checkbox("Target", &Menu.esp.target);
}

static void MenuTank()
{
    ImGui::Checkbox("Infinity bullet", &Menu.tank.bInfinityBullet);
    ImGui::Checkbox("Firerate", &Menu.tank.bFireRate);

    if (ImGui::Checkbox("Car God Mode", &s_CarGodModeEnabled))
        ToggleCarGodMode(s_CarGodModeEnabled);
}

static bool bShowInfo = true;

static void ShowInfo(bool* p_open)
{
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImVec2 size = ImVec2(600.0f, 300.0f);
    ImVec2 pos = ImVec2(viewport->Pos.x + (viewport->Size.x - size.x) * 0.5f, 
                        viewport->Pos.y + (viewport->Size.y - size.y) * 0.5f);

    ImGui::SetNextWindowPos(pos, ImGuiCond_Appearing);
    ImGui::SetNextWindowSize(size);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | 
                             ImGuiWindowFlags_NoResize | 
                             ImGuiWindowFlags_NoCollapse | 
                             ImGuiWindowFlags_AlwaysAutoResize;

    if (ImGui::Begin("Changelog / Update Info", p_open, flags))
    {
        ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Latest Changes:");
        ImGui::Separator();
        
        ImGui::BulletText("Fixed crash in load");
        ImGui::BulletText("Refactored code");
        ImGui::BulletText("New features added");
        ImGui::BulletText("Some features that were not added to the menu are enabled by default.");

        ImGui::Spacing();
        ImGui::Separator();

        float windowWidth = ImGui::GetWindowSize().x;
        float buttonWidth = 100.0f;
        ImGui::SetCursorPosX((windowWidth - buttonWidth) * 0.5f);
        
        if (ImGui::Button("Close", ImVec2(buttonWidth, 0)))
        {
            if (p_open) *p_open = false;
        }
    }
    ImGui::End();
}

struct Kaaba {
    bool opened = false;
    float animation_progress = 0.0f; 
    float swipe_start_y = 0.0f;
    bool is_swiping = false;
} Ummah;

static void OnRenderGUI()
{
    // if (bShowInfo)
        // return ShowInfo(&bShowInfo);

    /*
    ImGuiIO& io = ImGui::GetIO();

    float deltaTime = ImGui::GetIO().DeltaTime;
    ImDrawList* Tasbih = ImGui::GetForegroundDrawList();
    float screen_w = io.DisplaySize.x;
    float screen_h = io.DisplaySize.y;

    Tasbih->AddRectFilled(ImVec2((screen_w - 280) / 2, screen_h - 35), ImVec2((screen_w + 280) / 2, screen_h - 29), IM_COL32(255, 255, 255, 60), 10.0f);

    float step = deltaTime * 5.0f; 
    if (Ummah.opened)
        Ummah.animation_progress = fminf(Ummah.animation_progress + step, 1.0f);
    else
        Ummah.animation_progress = fmaxf(Ummah.animation_progress - step, 0.0f);

    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, Ummah.animation_progress);
    */

    /*
    if (Ummah.animation_progress < 0.99f && !ImGui::IsMouseDragging(0)) {
        float offset_y = (1.0f - Ummah.animation_progress) * 120.0f;
        ImGui::SetNextWindowPos(ImVec2(screen_w/2.0f, (screen_h/2.0f) + offset_y), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    }
    */

    if (ImGui::Begin("Haniball v0.1.0", nullptr))
    {

        if (ImGui::BeginTabBar("MainTabBar"))
        {
            if (ImGui::BeginTabItem("Esp"))
            {
                MenuEsp();
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Weapon Menu"))
            {
                MenuWeapon();
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Game"))
            {
                MenuGame();
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Player"))
            {
                MenuPlayer();
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Enemy"))
            {
                MenuEnemy();
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Tank"))
            {
                MenuTank();
                ImGui::EndTabItem();
            }
            /*
            if (ImGui::CollapsingHeader("Anti Cheater"))
                MenuAntiCheater();
            */
            ImGui::EndTabBar();
        }
    }
    ImGui::End();

    // ImGui::PopStyleVar();
}


static uintptr_t getPlayerDir(uintptr_t camera, uintptr_t localPlayer, float value)
{
    value *= 360.0f;

    uintptr_t Animator = *(uintptr_t*)(localPlayer + 0x20);
    if (!Animator)
        return 0x0;

    uintptr_t transform = ((uintptr_t(*)(uintptr_t, int))(libaddress + 0x3cdfec4))(Animator, 10);
    if (!transform)
        return 0x0;

    Vector3 localPosition = ((Vector3(*)(uintptr_t))(Transform_get_position->methodPointer))(transform);

    Vector3 direction = ((Vector3(*)(uintptr_t))(libaddress + 0x3d5a1f4))(
                ((uintptr_t(*)(uintptr_t))(Component_get_transform->methodPointer))(camera)
            );

	uintptr_t targetPlayer = 0x0;
    for (auto& player : s_PlayersList)
    {
        if (!((bool(*)(uintptr_t))(libaddress + 0x3d4f838))(player))
            continue;

        uintptr_t Animator = *(uintptr_t*)(player + 0x20);
        if (!Animator)
            continue;

        uintptr_t transform = ((uintptr_t(*)(uintptr_t, int))(libaddress + 0x3cdfec4))(Animator, 10);
        if (!transform)
            continue;

        Vector3 position = ((Vector3(*)(uintptr_t))(Transform_get_position->methodPointer))(transform);

        Vector3 dir = Vector3::Normalized(position - localPosition);

        float angle = Vector3::Angle(dir, direction) * 360;

        float distanceToMe = Vector3::Distance(localPlayer, position);
        if (angle < value)
        {
            targetPlayer = player;
            break;
        }
	}
	return targetPlayer;
}

static void OnDrawBackground(ImDrawList* draw_list)
{
    if (!s_PlayerNetworkLocalPlayer)
        return;

    uintptr_t camera = ((uintptr_t(*)(void))(libaddress + 0x3cf4d38))();
    if (!camera)
        return;

    auto target = getPlayerDir(camera, s_PlayerNetworkLocalPlayer, Menu.Weapon.fov);

    auto& io = ImGui::GetIO();

    for (auto& player : s_PlayersList)
    {
        if (!((bool(*)(uintptr_t))(libaddress + 0x3d4f838))(player) || player == target)
            continue;

        uintptr_t Animator = *(uintptr_t*)(player + 0x20);
        if (!Animator)
            continue;

        uintptr_t transform = ((uintptr_t(*)(uintptr_t, int))(libaddress + 0x3cdfec4))(Animator, 10);
        if (!transform)
            continue;

        Vector3 position = ((Vector3(*)(uintptr_t))(Transform_get_position->methodPointer))(transform);

        Vector3 posInScreen = ((Vector3(*)(uintptr_t, Vector3))(libaddress + 0x3cf4710))(camera, position);
        if (posInScreen.Z < 0.1f)
            continue;

        if (Menu.esp.line)
        {
            draw_list->AddLine(ImVec2(io.DisplaySize.x / 2.0f, io.DisplaySize.y),
                ImVec2(posInScreen.X,
                io.DisplaySize.y - posInScreen.Y), false ? IM_COL32(255, 255, 0, 255) : IM_COL32(255, 0, 0, 255),
            0.7f);
        }
    }

    if (Menu.esp.target && target)
    {
        uintptr_t Animator = *(uintptr_t*)(target + 0x20);
        if (!Animator)
            return;

        uintptr_t transform = ((uintptr_t(*)(uintptr_t, int))(libaddress + 0x3cdfec4))(Animator, 10);
        if (!transform)
            return;

        Vector3 position = ((Vector3(*)(uintptr_t))(Transform_get_position->methodPointer))(transform);
        Vector3 posInScreen = ((Vector3(*)(uintptr_t, Vector3))(libaddress + 0x3cf4710))(camera, position);
        if (posInScreen.Z < 0.1f)
            return;

        draw_list->AddLine(ImVec2(io.DisplaySize.x / 2.0f, io.DisplaySize.y),
            ImVec2(posInScreen.X,
            io.DisplaySize.y - posInScreen.Y), true ? IM_COL32(255, 255, 0, 255) : IM_COL32(255, 0, 0, 255),
        0.7f);
    }
}

void (*CallAnticCheatCheck)(uintptr_t);
void _CallAnticCheatCheck(uintptr_t instance)
{
    LOGI("CallAnticCheatCheck");

    if (bInitializedLoad)
        return;
    bInitializedLoad = 1;

    auto gameObject = invoke<Il2CppObject*>(Resources_Load, NULL, API::il2cpp_string_new("PrefabLogin"));
    if (gameObject == NULL)
    {
        LOGE("[!] Fail to load gameObject");
    } else
    {
        LOGD("[+] Instantiate scene.");

        if (invoke<Il2CppObject*>(Object_Instantiate, NULL, gameObject) == NULL)
        {
            LOGE("[!] Fail to Instantiate gameObject");
        } else
        {
            LOGI("[+] Loading second scene.");

            ((uintptr_t (*)(int, int))(libaddress + 0x3d66558))(1, 0);
        }
    }
}

static Il2CppClass* GetPlayerCombinedInfoRequestParams_class = NULL;
static Il2CppClass* LoginWithCustomIDRequest_class = NULL;

bool (*PlayerPrefs_HasKey)(Il2CppString*);

static const MethodInfo* PlayerPrefs_SetString = NULL;
static const MethodInfo* PlayerPrefs_GetString = NULL;

std::string generate_random_string(size_t length)
{
    const std::string characters =
        "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";

    std::random_device rd; 
    std::mt19937 engine(rd()); 
    std::uniform_int_distribution<> dist(0, characters.size() - 1);

    std::string random_string;
    random_string.reserve(length);

    for (size_t i = 0; i < length; ++i) {
        random_string += characters[dist(engine)];
    }
    
    return random_string;
}

void (*PlayFabClientAPI_LoginWithAndroidDeviceID)(uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t);
void _PlayFabClientAPI_LoginWithAndroidDeviceID(uintptr_t request, uintptr_t resultCallback, uintptr_t errorCallback, uintptr_t customData, uintptr_t extraHeaders)
{
    /*
    if (!Menu.Game.bAdminAccount)
        return LoginWithAndroidDeviceID(a, b, c, d, e);
*/
    // Login on admin account
    /*
    Il2CppObject* LoginWithCustomIDRequest = il2cpp_object_new(LoginWithCustomIDRequest_class);
    if (LoginWithCustomIDRequest != NULL)
    {
        ((void(*)(Il2CppObject*))(libaddress + 0x130e808))(LoginWithCustomIDRequest);

        *(Il2CppString**)((uintptr_t)LoginWithCustomIDRequest + 0x20) = *(Il2CppString**)(request + 0x28);

        *(Il2CppString**)((uintptr_t)LoginWithCustomIDRequest + 0x10) = il2cpp_string_new("a_6439231238704398805");

        *(Il2CppObject**)((uintptr_t)LoginWithCustomIDRequest + 0x18) = il2cpp_object_new(GetPlayerCombinedInfoRequestParams_class);

        uintptr_t InfoRequestParameters = *(uintptr_t*)((uintptr_t)LoginWithCustomIDRequest + 0x18);
        *(bool*)(InfoRequestParameters + 0x8) = true;
        *(bool*)(InfoRequestParameters + 0x9) = true;
        *(bool*)(InfoRequestParameters + 0xa) = true;
        *(bool*)(InfoRequestParameters + 0xb) = true;
        *(bool*)(InfoRequestParameters + 0xc) = true;
        *(bool*)(InfoRequestParameters + 0xd) = true;
        *(bool*)(InfoRequestParameters + 0xe) = true;
        *(bool*)(InfoRequestParameters + 0xf) = true;
        *(bool*)(InfoRequestParameters + 0x10) = true;
        *(bool*)(InfoRequestParameters + 0x11) = true;

        ((void(*)(Il2CppObject*, uintptr_t, uintptr_t, uintptr_t, uintptr_t))(libaddress + 0x1834f5c))(LoginWithCustomIDRequest, resultCallback, errorCallback, customData, extraHeaders);
    }
    */
    
    auto rstr = generate_random_string(46);

    auto key = API::il2cpp_string_new("AccounIDx");
    if (!PlayerPrefs_HasKey(key))
    {
        invoke<Il2CppObject*>(PlayerPrefs_SetString, NULL, key, API::il2cpp_string_new(rstr.c_str()));
    }

    auto value = invoke<Il2CppString*>(PlayerPrefs_GetString, NULL, key, API::il2cpp_string_new(rstr.c_str()));

    LOGI("Value: %s", to_string(value).c_str());

    *(Il2CppString **)(request + 0xC) = value;
    *(Il2CppString **)(request + 0x10) = value;
    *(bool *)(request + 0x14) = true;

    PlayFabClientAPI_LoginWithAndroidDeviceID(request, resultCallback, errorCallback, customData, extraHeaders);
}

bool _PlayerPrefs_HasKey(Il2CppString* key)
{
    if (key != NULL)
    {
        auto str = to_string(key);

        if (str.find("Ads_Block") != std::string::npos || str.find("Vip") != std::string::npos)
        {
            return true;
        }
    }
    return PlayerPrefs_HasKey(key);
}

void (*BaseManager_MovementLogicRPC)(uintptr_t, uintptr_t);
void _BaseManager_MovementLogicRPC(uintptr_t instance, uintptr_t data)
{
    if (Menu.Game.bAntiKicked)
        return;

    BaseManager_MovementLogicRPC(instance, data);
}

/*
static std::map<int, std::vector<std::tuple<long long, std::string>>> s_PlayersBlackListChat;
static std::vector<std::string> s_Messages;
static std::vector<int> s_PlayersInBlackList;
void (*BaseManager_MessageMain)(uintptr_t, uint8_t, Il2CppString*);
void _BaseManager_MessageMain(uintptr_t instance, uint8_t playerID, Il2CppString* message)
{
    if (Menu.AntiCheat.bSpammerChat)
        return;

    s_PlayersBlackListChat[playerID].emplace_back(getTimestamp(), to_string(message));

    if (s_PlayersBlackListChat[playerID].size() > 10)
    {
        auto& vector = s_PlayersBlackListChat[playerID];
        size_t lenght = vector.size();

        long long firstMessage = std::get<0>(vector[0]);
        long long lastMessage = std::get<0>(vector[lenght - 1]);

        if ((firstMessage - lastMessage) < 2)
        {
            LOGE("[!] Add in black list: %d", (int)playerID);
        }
        return;
    }

    BaseManager_MessageMain(instance, playerID, message);
}
*/

uintptr_t (*Instantiate)(Il2CppString* prefabName, Vector3 position, uintptr_t rotation, int group, uintptr_t data);
uintptr_t _Instantiate(Il2CppString* prefabName, Vector3 position, uintptr_t rotation, int group, uintptr_t data)
{
    LOGE("Player: %s", to_string(prefabName).c_str());
    return Instantiate(prefabName, position, rotation, group, data);
}

static const MethodInfo* PhotonNetwork_get_AppVersion = NULL;

bool (*PhotonNetwork_ConnectUsingSettings)(uintptr_t appSettings, bool startInOfflineMode);
bool _PhotonNetwork_ConnectUsingSettings(uintptr_t appSettings, bool startInOfflineMode)
{
    if (appSettings)
        *(Il2CppString**)(appSettings + 0x18) = API::il2cpp_string_new("13");

    // bool result = PhotonNetwork_ConnectUsingSettings(appSettings, startInOfflineMode);

    // Il2CppString* version = invoke<Il2CppString*>(PhotonNetwork_get_AppVersion, NULL);
    // while (version == NULL)
    //     version = invoke<Il2CppString*>(PhotonNetwork_get_AppVersion, NULL);
    //
    // LOGI("[+] AppVersion: %s", to_string(version).c_str());
    //
    // LOGE("[+] AppVersion: %s", to_string(*(Il2CppString**)(appSettings + 0x18)).c_str());
    // LOGE("[+] AppID: %s", to_string(*(Il2CppString**)(appSettings + 0x8)).c_str());
    
    return PhotonNetwork_ConnectUsingSettings(appSettings, startInOfflineMode);
}

/*
void (*PlayerHealth_TakeDamage)(uintptr_t, float, Vector3);
void _PlayerHealth_TakeDamage(uintptr_t instance, float damage, Vector3 position)
{
    uintptr_t pvCache = *(uintptr_t*)(instance + 0x10);
    if (pvCache && *(bool*)(pvCache + 0x40) && Menu.Player.bGodMod)
        return;

    PlayerHealth_TakeDamage(instance, damage, position);
}
*/

void (*PlayerShooter_Update)(uintptr_t);
void _PlayerShooter_Update(uintptr_t instance)
{
    uintptr_t pvCache = *(uintptr_t*)(instance + 0x10);
    if (pvCache && *(bool*)(pvCache + 0x40) && Menu.Weapon.bAimBot)
    {
        uintptr_t camera = ((uintptr_t(*)(void))(libaddress + 0x3cf4d38))();
        if (camera)
        {
            auto target = getPlayerDir(camera, s_PlayerNetworkLocalPlayer, Menu.Weapon.fov);
            if (target)
            {
                uintptr_t Animator = *(uintptr_t*)(target + 0x20);

                uintptr_t targetHeadTransform = ((uintptr_t(*)(uintptr_t, int))(libaddress + 0x3cdfec4))(Animator, 10);

                uintptr_t Animator2 = *(uintptr_t*)(s_PlayerNetworkLocalPlayer + 0x20);

                uintptr_t transform2 = ((uintptr_t(*)(uintptr_t, int))(libaddress + 0x3cdfec4))(Animator2, 10);

                Vector3 position = ((Vector3(*)(uintptr_t))(Transform_get_position->methodPointer))(targetHeadTransform);
                Vector3 localPosition2 = ((Vector3(*)(uintptr_t))(Transform_get_position->methodPointer))(transform2);

                Vector3 dir = Vector3::Normalized(position - localPosition2);

                uintptr_t ShotDirectionTransform = *(uintptr_t*)(instance + 0x48);

                ((void (*)(uintptr_t, Quaternion))(Transform_set_rotation->methodPointer))(ShotDirectionTransform, Quaternion::LookRotation(dir));
            }
        }
    }
    // ((void (*)(uintptr_t))(libaddress + 0x1802f30))(instance);
    // ((void (*)(uintptr_t))(libaddress + 0x180483c))(instance);
    // ((void (*)(uintptr_t))(libaddress + 0x1805494))(instance);

    if (Menu.Weapon.bFireRate)
        ((void (*)(uintptr_t))(libaddress + 0x180b0e0))(instance);
    // ((void (*)(uintptr_t))(libaddress + 0x180b314))(instance);


    // *(bool*)(instance + 0x2c) = true;
    // *(bool*)(instance + 0x38) = true;

    if (instance)
    {
        uintptr_t pvCache = *(uintptr_t*)(instance + 0x10);

        uintptr_t WeaponData = *(uintptr_t*)(instance + 0x1c);
        if (WeaponData && *(bool*)(pvCache + 0x40))
        {
            /*
            if (Menu.Weapon.bInfinityBullet)
            {
                CryptoInt3_CryptoInt3(WeaponData + 0x1c, 2); // max bullet
                CryptoInt3_CryptoInt3(WeaponData + 0x2c, 2); // current bullet
            }

            if (Menu.Weapon.bFireRate)
                ObscuredFloat_ObscuredFloat(WeaponData + 0x3c, 0.01f);
            */

            // CryptoInt3_CryptoInt3(WeaponData + 0xc, 100); // damage
        }
    }
    PlayerShooter_Update(instance);


    if (Menu.Weapon.bInfinityBullet)
        ((void (*)(uintptr_t))(libaddress + 0x180cecc))(instance);
}

void (*PlayerCharacterController_LateUpdate)(uintptr_t);
void _PlayerCharacterController_LateUpdate(uintptr_t instance)
{
    ObscuredFloat_ObscuredFloat(instance + 0x138, 5.0f + Menu.Player.speed);
    ObscuredFloat_ObscuredFloat(instance + 0x150, 3.0f + Menu.Player.speed);

    uintptr_t CharacterMovement = *(uintptr_t*)(instance + 0x128);
    if (CharacterMovement)
    {
        // Para whallhack
        /*
        uintptr_t BaseGroundDetection = *(uintptr_t*)(CharacterMovement + 0x78);
        if (BaseGroundDetection)
        {
            auto groundCollider = ((uintptr_t(*)(uintptr_t))(libaddress + 0x13c42e4))(BaseGroundDetection);
            if (groundCollider)
            {
                ((void(*)(uintptr_t, bool))(libaddress + 0x3dd4de8))(groundCollider, false);
            }
        }
        */
    }

    /// disable water
    // *(int *)(instance + 0x1d4) = 0;

    PlayerCharacterController_LateUpdate(instance);
}

void (*BaseManager_Start)(uintptr_t);
void _BaseManager_Start(uintptr_t instance)
{
    BaseManager_Start(instance);

    UnlockAllCatalogItens();

    Il2CppObject* localPlayer = invoke<Il2CppObject*>(PhotonNetwork_get_LocalPlayer, NULL);
    if (localPlayer != NULL)
    {
        SetPlayerSkin(localPlayer, static_cast<int16_t>(Menu.Player.skinID));

        // auto hashtable = il2cpp_object_new(Hashtable);
        // invoke<Il2CppObject*>(Hashtable_set_Item, hashtable, il2cpp_string_new("p"), il2cpp_string_new("#####"));
        // invoke<Il2CppObject*>(Hashtable_set_Item, hashtable, il2cpp_string_new("a"), il2cpp_string_new("#####"));

        // SetPlayerHashtable(localPlayer, hashtable);
    }

    *(int*)(instance + 0x14) = 1;
}

void (*bl_PlayerSetup_Start)(uintptr_t);
void _bl_PlayerSetup_Start(uintptr_t instance)
{
    bl_PlayerSetup_Start(instance);

    if (*(bool*)(instance + 0x24))
    {
        s_PlayerNetworkLocalPlayer = instance;
    } else {
        s_PlayersList.push_back(instance);
    }
}

void (*bl_PlayerSetup_OnDestroy)(uintptr_t);
void _bl_PlayerSetup_OnDestroy(uintptr_t instance)
{
    if (instance)
    {
        if (*(bool*)(instance + 0x24))
        {
            s_PlayerNetworkLocalPlayer = 0x0;
        } else
        {
            s_PlayersList.erase(std::remove(s_PlayersList.begin(), s_PlayersList.end(), instance), s_PlayersList.end());
        }
    }

    bl_PlayerSetup_OnDestroy(instance);
}

void (*bl_PlayerSetup_LateUpdate)(uintptr_t);
void _bl_PlayerSetup_LateUpdate(uintptr_t instance)
{
    bl_PlayerSetup_LateUpdate(instance);

    if ((!*(bool*)(instance + 0x24)))
    {
        uintptr_t PlayerNetwork = *(uintptr_t*)(instance + 0x14);
        if (PlayerNetwork)
        {
            uintptr_t CapsuleCollider = *(uintptr_t*)(PlayerNetwork + 0x4c);
            if (CapsuleCollider && Menu.enemy.radius > 0.0f)
            {
                ((void(*)(uintptr_t, float))(libaddress + 0x3dd5c38))(CapsuleCollider, 0.550000f + Menu.enemy.radius);
            }

            uintptr_t PlayerHealth = *(uintptr_t*)(PlayerNetwork + 0x38);
            if (PlayerHealth && Menu.enemy.bAimKill)
            {
                uintptr_t Animator = *(uintptr_t*)(instance + 0x20);
                if (!Animator)
                    return;

                uintptr_t transform = ((uintptr_t(*)(uintptr_t, int))(libaddress + 0x3cdfec4))(Animator, 10);
                if (!transform)
                    return;

                Vector3 position = ((Vector3(*)(uintptr_t))(Transform_get_position->methodPointer))(transform);

                ((void(*)(uintptr_t, float, Vector3, int))(libaddress + 0x118177c))(PlayerHealth, 20.0f, position, 0);
            }
        }
    }
}

void (*PlayerNetwork_OnPhotonSerializeView)(uintptr_t, uintptr_t, uintptr_t);
void _PlayerNetwork_OnPhotonSerializeView(uintptr_t instance, uintptr_t PhotonStream, uintptr_t PhotonMessageInfo)
{
    if (*(bool*)(instance + 0x54) && Menu.Player.bGhostMode)
    {
        if (!Menu.Player.bGhostModeChange)
        {
            return;
        }
        Menu.Player.bGhostModeChange = false;

        uintptr_t transform = ((uintptr_t(*)(uintptr_t))(Component_get_transform->methodPointer))(*(uintptr_t*)(instance + 0x24));

        Vector3 position = ((Vector3(*)(uintptr_t))(Transform_get_position->methodPointer))(transform);

        float max = std::numeric_limits<float>::max();

        ((void(*)(uintptr_t, Vector3))(Transform_set_position->methodPointer))(transform, Vector3{max, max, max});

        PlayerNetwork_OnPhotonSerializeView(instance, PhotonStream, PhotonMessageInfo);

        ((void(*)(uintptr_t, Vector3))(Transform_set_position->methodPointer))(transform, position);

        return;
    }

    PlayerNetwork_OnPhotonSerializeView(instance, PhotonStream, PhotonMessageInfo);
}

void (*Application_Quit)(int);
void _Application_Quit(int exitCode)
{
    LOGI("Quit");
}

void (*PhotonView_RPCFCN)(uintptr_t, Il2CppString*, int, Il2CppArraySize*);
void _PhotonView_RPCFCN(uintptr_t instance, Il2CppString* methodName, int target, Il2CppArraySize* parameters)
{
    auto name = to_string(methodName);

    LOGE("[ ===== PhotonView::RPC ===== ]");
    LOGE("Method: %s", name.c_str());

    Il2CppObject** params = (Il2CppObject**)parameters->vector;
    for (size_t i=0;i<parameters->max_length;i++)
    {
        if (params[i] == NULL)
            continue;

        std::string name;

        if (strcmp(params[i]->klass->name, "Byte") == 0 || strcmp(params[i]->klass->name, "Int32") == 0 || strcmp(params[i]->klass->name, "Int16") == 0)
        {
            int value = *(int*)API::il2cpp_object_unbox(params[i]);

            name += params[i]->klass->name;

            name += "(" + std::to_string(value) + ")";
        } else if (strcmp(params[i]->klass->name, "String") == 0)
        {
            name += "string(" + to_string((Il2CppString*)params[i]) + ")";
        } else if (strcmp(params[i]->klass->name, "Vector3") == 0)
        {
            Vector3 value = *(Vector3*)API::il2cpp_object_unbox(params[i]);

            name += "(" + std::to_string(value.X) + ", " + std::to_string(value.Y) + ", " + std::to_string(value.Z) + ")";
        } else
        {
            name += params[i]->klass->name;
        }

        LOGE("Params: %s", name.c_str());
    }

    if (Menu.Weapon.bHitKill)
    {
        if (name.find("IIIIIIIIIIIIIIIII") != std::string::npos || name.find("RPCTakeDamage") != std::string::npos)
        {
            float damage = 300.0f;

            params[0] = API::il2cpp_value_box(Single_class, &damage);
        }
    }

    PhotonView_RPCFCN(instance, methodName, target, parameters);
}

void (*bl_TankFunctions_LateUpdate)(uintptr_t);
void _bl_TankFunctions_LateUpdate(uintptr_t instance)
{
    uintptr_t RTC_TankGunController = *(uintptr_t*)(instance + 0xf8);
    if (RTC_TankGunController && Menu.tank.bInfinityBullet)
    {
        // Infinity Bullet
        CryptoInt_CryptoInt(RTC_TankGunController + 0xe8, 2);
        CryptoInt_CryptoInt(RTC_TankGunController + 0xf8, 2);
    }

    bl_TankFunctions_LateUpdate(instance);
}

float (*RTC_TankGunController_get_reloadTime)(uintptr_t);
float _RTC_TankGunController_get_reloadTime(uintptr_t instance)
{
    return Menu.tank.bFireRate ? 0.1f : RTC_TankGunController_get_reloadTime(instance);
}

static void Setbl_ItemBuy(uintptr_t instance)
{
    ObscuredInt_ObscuredInt(instance + 0x34, 0);

    ObscuredBool_ObscuredBool(instance + 0x54, true);
}

static void SetUnlockShop(uintptr_t offset)
{
    List* m_Items = *(List**)(offset);
    if (m_Items != NULL)
    {
        for (int32_t i=0;i<m_Items->size;i++)
        {
            uintptr_t bl_ItemBuy = (uintptr_t)m_Items->items->vector[i];

            Setbl_ItemBuy(bl_ItemBuy);
        }
    }
}

static void UnlockCharacterCatalogList(uintptr_t instance)
{
    List* m_CharacterCatalogList = *(List**)(instance + 0x70);
    if (m_CharacterCatalogList != NULL)
    {
        for (int32_t i=0;i<m_CharacterCatalogList->size;i++)
        {
            uintptr_t bl_CharacterCatalogShop = (uintptr_t)m_CharacterCatalogList->items->vector[i];
            if (!bl_CharacterCatalogShop)
                continue;

            List* m_PLayerItems = *(List**)(bl_CharacterCatalogShop + 0x3c);
            for (int32_t i=0;i<m_PLayerItems->size;i++)
            {
                uintptr_t bl_ItemBuy = (uintptr_t)m_PLayerItems->items->vector[i];
                if (!bl_ItemBuy)
                    continue;

                ObscuredInt_ObscuredInt(bl_ItemBuy + 0x34, 0);

                ObscuredBool_ObscuredBool(bl_ItemBuy + 0x54, true);

                // ObscuredBool_ObscuredBool(bl_ItemBuy + 0x6c, true);
                // ObscuredBool_ObscuredBool(bl_ItemBuy + 0x78, true);
                // ObscuredBool_ObscuredBool(bl_ItemBuy + 0x84, true);
            }
        }
    }
}

static void UnlockWeaponShop(uintptr_t instance)
{
    List* m_WeaponItems = *(List**)(instance +  + 0x6c);
    for (int32_t i=0;i<m_WeaponItems->size;i++)
    {
        uintptr_t bl_CharacterCatalogShop = (uintptr_t)m_WeaponItems->items->vector[i];
        if (!bl_CharacterCatalogShop)
            continue;

        List* m_WeaponSkins = *(List**)(bl_CharacterCatalogShop + 0x110);
        if (m_WeaponSkins == NULL)
            return;

        for (int32_t i=0;i<m_WeaponSkins->size;i++)
        {
            uintptr_t bl_ItemBuy = (uintptr_t)m_WeaponSkins->items->vector[i];
            if (!bl_ItemBuy)
                continue;

            ObscuredInt_ObscuredInt(bl_ItemBuy + 0x34, 0);

            ObscuredBool_ObscuredBool(bl_ItemBuy + 0x54, true);
        }
    }
}

static bool bLoggedInAccount = false;

static FieldInfo* bl_AccountInfo_PlayFabPlayerID = NULL;

void (*bl_AccountInfo_OnRegister)(uintptr_t);
void _bl_AccountInfo_OnRegister(uintptr_t instance)
{
    bl_AccountInfo_OnRegister(instance);

    uintptr_t bl_Shop = ((uintptr_t(*)(void))(libaddress + 0x18d177c))();
    if (!bl_Shop)
        return;

    Menu.Player.skinID = ((int(*)(uintptr_t))(libaddress + 0xf73cac))(bl_Shop + 0x144);

    bLoggedInAccount = true;
}

void (*bl_Shop_Update)(uintptr_t);
void _bl_Shop_Update(uintptr_t instance)
{
    bl_Shop_Update(instance);

    /*
    SetUnlockShop(instance + 0x50);
    SetUnlockShop(instance + 0x54);
    SetUnlockShop(instance + 0x58);
    SetUnlockShop(instance + 0x5c);

    UnlockCharacterCatalogList(instance);
    UnlockWeaponShop(instance);
    */
}

void (*bl_Shop_AcceptPlayer)(uintptr_t);
void _bl_Shop_AcceptPlayer(uintptr_t instance)
{
    bl_Shop_AcceptPlayer(instance);

    Menu.Player.skinID = ((int(*)(uintptr_t))(libaddress + 0xf73cac))(instance + 0x144);
}

void (*bl_Shop_Start)(uintptr_t);
void _bl_Shop_Start(uintptr_t instance)
{
    bl_Shop_Start(instance);

    if (bLoggedInAccount)
        ObscuredInt_ObscuredInt(instance + 0x144, Menu.Player.skinID);
}

void (*Rocket_Start)(uintptr_t);
void _Rocket_Start(uintptr_t instance)
{
    if (!instance)
        return;

    Rocket_Start(instance);

    auto ExplodeSettings = *(uintptr_t*)(instance + 0x10);
    if (ExplodeSettings)
    {
        float damage = *(float *)(ExplodeSettings + 0x10);
        float max_damage = *(float *)(ExplodeSettings + 0x14);

        uintptr_t multiplierDamage = ExplodeSettings + 0x18;
        uintptr_t multiplierForce = ExplodeSettings + 0x30;
        uintptr_t m_ExplosionForcee = ExplodeSettings + 0x48;
        uintptr_t m_ExplosionRadiuss = ExplodeSettings + 0x60;
        float m_ExplosionForcePlayer = *(float*)(ExplodeSettings + 0x78);

        int type = *(float*)(instance + 0x28);

        LOGE("===== Rocket =====");
        LOGE("damage: %f", damage);
        LOGE("max damage: %f", max_damage);
        LOGE("multiplier Damage: %f", ((float(*)(uintptr_t))(libaddress + 0xf73488))(multiplierDamage));
        LOGE("multiplier Force: %f", ((float(*)(uintptr_t))(libaddress + 0xf73488))(multiplierForce));
        LOGE("explosion Force: %f", ((float(*)(uintptr_t))(libaddress + 0xf73488))(m_ExplosionForcee));
        LOGE("explosion Radius: %f", ((float(*)(uintptr_t))(libaddress + 0xf73488))(m_ExplosionRadiuss));
        LOGE("explosion force player: %f", m_ExplosionForcePlayer);

        // LOGE("Type: %d", type);

        if (type == 0)
        {
            bool isMine = *(bool*)(instance + 0x2c);
            {
                auto& explosion = s_WeaponExplossionSettingsList[isMine ? 0 : 1];

                // Damage
                // *(float *)(ExplodeSettings + 0x10) = 100.0f + explosion.damage.x;

                ObscuredFloat_ObscuredFloat(multiplierDamage, explosion.damage.X);

                // m_MaxDamage
                // if (isMine)
                    // *(float *)(ExplodeSettings + 0x14) = 1000.0f;

                // m_ExplosionForcePlayer
                *(float *)(ExplodeSettings + 0x78) = 8000.0f + explosion.force.X;

                ObscuredFloat_ObscuredFloat(m_ExplosionRadiuss, 15.0f + explosion.radius.X);
                ObscuredFloat_ObscuredFloat(m_ExplosionForcee, 8000.0f + explosion.force.X);
            }
        }
    }
}


void (*Rocket_Update)(uintptr_t);
void _Rocket_Update(uintptr_t instance)
{
    Rocket_Update(instance);

    if (!(*(bool*)(instance + 0x2c)))
        return;

    uintptr_t camera = ((uintptr_t(*)(void))(libaddress + 0x3cf4d38))();
    if (!camera || !s_PlayerNetworkLocalPlayer)
        return;

    auto target = getPlayerDir(camera, s_PlayerNetworkLocalPlayer, Menu.Weapon.fov);
    if (!target)
        return;

    auto transform = ((uintptr_t(*)(uintptr_t))(Component_get_transform->methodPointer))(instance);

    uintptr_t Animator = *(uintptr_t*)(target + 0x20);
    if (!Animator)
        return;

    uintptr_t HipTransform = ((uintptr_t(*)(uintptr_t, int))(libaddress + 0x3cdfec4))(Animator, 10);
    if (!HipTransform)
        return;

    Vector3 rocketPos = ((Vector3(*)(uintptr_t))(Transform_get_position->methodPointer))(transform);
    Vector3 position = ((Vector3(*)(uintptr_t))(Transform_get_position->methodPointer))(HipTransform);

    Vector3 direction = Vector3::Normalized(position - rocketPos);

    auto Rigidbody_Type = invoke<Il2CppObject*>(Type_GetType, NULL, API::il2cpp_string_new("UnityEngine.Rigidbody, UnityEngine"));

    auto gameObject = invoke<Il2CppObject*>(Component_get_gameObject, (Il2CppObject*)instance);

    auto Rigidbody = invoke<Il2CppObject*>(GameObject_GetComponent, gameObject, Rigidbody_Type);
    if (Rigidbody != NULL)
    {
        LOGI("OKK: %.2f, %.2f, %.2f", direction.X, direction.Y, direction.Z);

        Vector3 currentVelocity = ((Vector3(*)(Il2CppObject*))(libaddress + 0x3dd3364))(Rigidbody);

        float speed = Vector3::Magnitude(currentVelocity);

        direction.X *= speed;
        direction.Y *= speed;
        direction.Z *= speed;


        float dt = ((float(*)(void))(libaddress + 0x3d55718))();

        Vector3 newDir = Vector3::Slerp(currentVelocity, direction, dt * Menu.Weapon.fovMissile);

        ((void(*)(Il2CppObject*, Vector3))(libaddress + 0x3dd3434))(Rigidbody, newDir);
    }
}


void (*OnResponse)(uintptr_t, Il2CppString*, uintptr_t);
void _OnResponse(uintptr_t instance, Il2CppString* response, uintptr_t reqContainer)
{
    if (response)
    {
        auto ApiEndpoint = *(Il2CppString**)(reqContainer + 0x10);
        auto FullURL = *(Il2CppString**)(reqContainer + 0x14);

        LOGE("ApiEndpoint: %s", to_string(ApiEndpoint).c_str());
        LOGE("FullURL: %s", to_string(FullURL).c_str());

        std::string str = to_string(response);

        std::string alvo = "\"isBanned\":false";
        std::string novo = "\"isBanned\":true";
        
        size_t pos = str.find(alvo);
        
        if (pos != std::string::npos) {
            str.replace(pos, alvo.length(), novo);
        }

        LOGE("JsonResponse: %s", str.c_str());

        response = API::il2cpp_string_new(str.c_str());
    }
    OnResponse(instance, response, reqContainer);
}

void (*Transport_Start)(uintptr_t);
void _Transport_Start(uintptr_t instance)
{
    Transport_Start(instance);

    if (instance)
        s_VehicleList.push_back(instance);
}

void (*Transport_OnDestroy)(uintptr_t);
void _Transport_OnDestroy(uintptr_t instance)
{
    if (instance)
        s_VehicleList.erase(std::remove(s_VehicleList.begin(), s_VehicleList.end(), instance), s_VehicleList.end());

    Transport_OnDestroy(instance);
}

void (*bl_SitDownObject_LateUpdate)(uintptr_t);
void _bl_SitDownObject_LateUpdate(uintptr_t instance)
{
    bl_SitDownObject_LateUpdate(instance);

    if (!Menu.enemy.bLockPlayerInChair)
        return;

    ObscuredInt_ObscuredInt(instance + 0x18, 15);

    uintptr_t pvCache = *(uintptr_t*)(instance + 0x10);

    for (auto& player : s_PlayersList)
    {
        uintptr_t PlayerNetwork = *(uintptr_t*)(player + 0x14);

        uintptr_t PhotonView = *(uintptr_t*)(PlayerNetwork + 0x58);

        uintptr_t Owner = *(uintptr_t*)(PhotonView + 0x50);

        int16_t actorNumber = static_cast<int16_t>(*(int*)((uintptr_t)Owner + 0xc));

        auto arr = (Il2CppArraySize*)API::il2cpp_array_new(Object_class, 1);

        uint8_t ss = 0;

        Il2CppObject** parameters = (Il2CppObject**)arr->vector;
        parameters[0] = API::il2cpp_value_box(Int16, &actorNumber);

        PhotonView_RPC(pvCache, API::il2cpp_string_new("SitDownObject"), 0, arr);

        PhotonView_RPC(pvCache, API::il2cpp_string_new("ExitObject"), 0, arr);
    }
}

Il2CppString* (*SystemInfo_get_DeviceUniqueIdentifier)();
Il2CppString* _SystemInfo_get_DeviceUniqueIdentifier()
{
    auto rstr = generate_random_string(46);

    auto key = API::il2cpp_string_new("AccounIDx");
    if (!PlayerPrefs_HasKey(key))
        invoke<Il2CppObject*>(PlayerPrefs_SetString, NULL, key, API::il2cpp_string_new(rstr.c_str()));

    auto value = invoke<Il2CppString*>(PlayerPrefs_GetString, NULL, key, API::il2cpp_string_new(rstr.c_str()));
    return value;
}

void (*bl_Shop_ChangeWeapon)(uintptr_t, List*, ObscuredInt, int, uintptr_t, int);
void _bl_Shop_ChangeWeapon(uintptr_t instance, List* shopItem, ObscuredInt _currentItem, int LR, uintptr_t virtualCurrencyIM, uintptr_t _takecurrentItem)
{
    Il2CppObject** vector = (Il2CppObject**)shopItem->items->vector;
    for (size_t i=0;i<shopItem->size;i++)
    {
        Il2CppObject* bl_ItemBuyWeapon = vector[i];

        uintptr_t BaseData = *(uintptr_t*)((uintptr_t)bl_ItemBuyWeapon + 0x114);

        Il2CppString* nameItem = *(Il2CppString**)(BaseData + 0xc);
        int itemID = *(int*)(BaseData + 0x10);

        s_WeaponMap.emplace(to_string(nameItem).c_str(), itemID);
    }

    bl_Shop_ChangeWeapon(instance, shopItem, _currentItem, LR, virtualCurrencyIM, _takecurrentItem);
}

bool (*RaiseEvent)(uint8_t eventCode, Il2CppObject* eventContent, Il2CppObject* raiseEventOptions, SendOptions sendOptions);
bool _RaiseEvent(uint8_t eventCode, Il2CppObject* eventContent, Il2CppObject* raiseEventOptions, SendOptions sendOptions)
{
    /*
    if (strcmp(eventContent->klass->name, "Hashtable") == 0)
    {
        auto str = ((Il2CppString*(*)(Il2CppObject*))(Hashtable_ToString->methodPointer))(eventContent);

        LOGI("Code: %d: %s", (int)eventCode, to_string(str).c_str());
    }
    */

    if (s_TargetCrash != -1)
    {
        *(uint8_t*)((uintptr_t)raiseEventOptions + 0x8) = 5;
        *(uint8_t*)((uintptr_t)raiseEventOptions + 0x10) = 0;

        std::vector<int> targets;
        if (s_TargetCrash != -2)
        {
            targets.push_back(s_TargetCrash);
        } else
        {
            Il2CppArraySize* players = invoke<Il2CppArraySize*>(PhotonNetwork_get_PlayerList, NULL);

            Il2CppObject** vector = (Il2CppObject**)players->vector;
            for (size_t i=0;i<players->max_length;i++)
            {
                Il2CppObject* player = vector[i];

                if (*(bool*)((uintptr_t)player + 0x10))
                    continue;

                int actorNumber = *(int*)((uintptr_t)player + 0xc);

                targets.push_back(actorNumber);
            }
        }

        auto TargetActors = (Il2CppArraySize*)API::il2cpp_array_new(Int32, targets.size());
        int32_t* objs = (int32_t*)TargetActors->vector;

        for (size_t i=0;i<targets.size();i++)
            objs[i] = targets[i];

        *(Il2CppObject**)((uintptr_t)raiseEventOptions + 0xc) = TargetActors;
    }

    return RaiseEvent(eventCode, eventContent, raiseEventOptions, sendOptions);
}

void (*bl_MainMenuUI_OnRoomListUpdate)(uintptr_t, List*);
void _bl_MainMenuUI_OnRoomListUpdate(uintptr_t instance, List* roomList)
{
    if (!Menu.Game.bUnlockRoom)
        return bl_MainMenuUI_OnRoomListUpdate(instance, roomList);

    uintptr_t* vector = (uintptr_t*)roomList->items->vector;
    for (size_t i=0;i<roomList->size;i++)
    {
        uintptr_t info = vector[i];
        if (!info)
            continue;

        *(bool*)(info + 0x8) = false;
        *(bool*)(info + 0x20) = true;
        *(bool*)(info + 0x21) = true;

        Il2CppObject* customProperties = *(Il2CppObject**)(info + 0xc);
        if (customProperties == nullptr)
            continue;

        invoke<Il2CppObject*>(Hashtable_set_Item, customProperties, API::il2cpp_string_new("p"), API::il2cpp_string_new(""));
    }

    bl_MainMenuUI_OnRoomListUpdate(instance, roomList);
}

void (*BaseManager_OnPlayerPropertiesUpdate)(uintptr_t, uintptr_t, uintptr_t);
void _BaseManager_OnPlayerPropertiesUpdate(uintptr_t instance, uintptr_t player, uintptr_t hashtable)
{
    Il2CppString* nickName = *(Il2CppString**)(player + 0x14);

    Il2CppString* s = ((Il2CppString*(*)(uintptr_t))(libaddress + 0x32d9070))(hashtable);
    if (nickName != NULL && s != NULL)
    {
        LOGI("Player: %s Hashtable: %s", to_string(nickName).c_str(), to_string(s).c_str());
    }
    BaseManager_OnPlayerPropertiesUpdate(instance, player, hashtable);
}

void (*AirFunctions_OnCollisionEnter)(uintptr_t, uintptr_t);
void _AirFunctions_OnCollisionEnter(uintptr_t instance, uintptr_t collider)
{}

bool bCanCheck = false;

bool (*FireBazooka)(uintptr_t);
bool _FireBazooka(uintptr_t instance)
{
    bCanCheck = true;

    // *(int*)(instance + 0x8) = 1;

    bool retVal = FireBazooka(instance);
    retVal = FireBazooka(instance);

    *(int*)(instance + 0x8) = 0;

    LOGI("FireBazooka: return %s", retVal ? "true" : "false");

    bCanCheck = false;

    return retVal;
}

int (*HasKey)(Il2CppString* key, int value);
int _HasKey(Il2CppString* key, int value)
{
    int v = HasKey(key, value);
    auto str = to_string(key);
    if (str.find("TimeRPG") != std::string::npos)
        return v - 1;

    return v;
}

int (*ObscuredInt_op_Implicit)(ObscuredInt);
int _ObscuredInt_op_Implicit(ObscuredInt instance)
{
    int retVal = ObscuredInt_op_Implicit(instance);
    if (bCanCheck)
    {
        return 5;
    }
    return retVal;
}

bool (*CanShoot)(uintptr_t);
bool _CanShoot(uintptr_t)
{
    return false;
}

static void Il2CppLoad()
{
    LOGI("[+] Initialized 'il2cpp' load...");

    il2cpp_registry_api(libaddress);

    LOGI("[+] Attach il2cpp.");

    Il2CppRuntime* runtime = lib::il2cpp_create_runtime(libaddress);
    if (runtime == NULL)
    {
        LOGE("[!] Fail to attach il2cpp.");
        return;
    }

    LOGI("[+] Il2cpp initialized.");

    // DobbyHook((void*)(libaddress + 0x18078ac), (void*)_CanShoot, (void**)&CanShoot);

    // DobbyHook((void*)(libaddress + 0xf73e2c), (void*)_ObscuredInt_op_Implicit, (void**)&ObscuredInt_op_Implicit);

    // DobbyHook((void*)(libaddress + 0xf6abe8), (void*)_HasKey, (void**)&HasKey);

    // DobbyHook((void*)(libaddress + 0x1810048), (void*)_FireBazooka, (void**)&FireBazooka);

    DobbyHook((void*)(libaddress + 0x14dab74), (void*)_AirFunctions_OnCollisionEnter, (void**)&AirFunctions_OnCollisionEnter);

    Il2CppClass* bl_MainMenuUI = lib::il2cpp_find_class(runtime->domain, "", "bl_MainMenuUI");
    if (bl_MainMenuUI != NULL)
    {
        auto OnRoomListUpdate = lib::il2cpp_find_method(bl_MainMenuUI, "OnRoomListUpdate", 1);
        if (OnRoomListUpdate != NULL)
            DobbyHook((void*)OnRoomListUpdate->methodPointer, (void*)_bl_MainMenuUI_OnRoomListUpdate, (void**)&bl_MainMenuUI_OnRoomListUpdate);
    }

    auto get_deviceUniqueIdentifier = lib::il2cpp_find_method(runtime->domain, "UnityEngine", "SystemInfo", "get_deviceUniqueIdentifier", 0);
    if (get_deviceUniqueIdentifier != NULL)
        DobbyHook((void*)get_deviceUniqueIdentifier->methodPointer, (void*)_SystemInfo_get_DeviceUniqueIdentifier, (void**)&SystemInfo_get_DeviceUniqueIdentifier);

    auto bl_SitDownObject = lib::il2cpp_find_class(runtime->domain, "", "bl_SitDownObject");
    if (bl_SitDownObject != NULL)
    {
        auto LateUpdate = lib::il2cpp_find_method(bl_SitDownObject, "LateUpdate", 0);
        if (LateUpdate != NULL)
            HOOK(LateUpdate, _bl_SitDownObject_LateUpdate, bl_SitDownObject_LateUpdate);
    }

    auto Transport = lib::il2cpp_find_class(runtime->domain, "", "Transport");
    if (Transport != NULL)
    {
        auto Start = lib::il2cpp_find_method(Transport, "Start", 0);
        if (Start != NULL)
            DobbyHook((void*)Start->methodPointer, (void*)_Transport_Start, (void**)&Transport_Start);

        auto OnDestroy = lib::il2cpp_find_method(Transport, "OnDestroy", 0);
        if (OnDestroy != NULL)
            DobbyHook((void*)OnDestroy->methodPointer, (void*)_Transport_OnDestroy, (void**)&Transport_OnDestroy);
    }

    // DobbyHook((void*)(libaddress + 0x105a158), (void*)_OnResponse, (void**)&OnResponse);

    RaiseEventOptions_Default = lib::il2cpp_find_field(lib::il2cpp_find_class(runtime->domain, "Photon.Realtime", "RaiseEventOptions"), "Default");
    SendOptions_SendReliable = lib::il2cpp_find_field(lib::il2cpp_find_class(runtime->domain, "ExitGames.Client.Photon", "SendOptions"), "SendReliable");

    auto Rocket = lib::il2cpp_find_class(runtime->domain, "", "Rocket");
    if (Rocket != NULL)
    {
        auto Start = lib::il2cpp_find_method(Rocket, "Start", 0);
        if (Start != NULL)
            HOOK(Start, _Rocket_Start, Rocket_Start);

        auto Update = lib::il2cpp_find_method(Rocket, "Update", 0);
        if (Update != NULL)
            HOOK(Update, _Rocket_Update, Rocket_Update);
    }

    /*
    if (il2cpp_dump("/sdcard/Android/data/com.SimpleSandbox2/files/dump.cs"))
        LOGI("[+] Dump done!");
    else
        LOGE("[!] Fail to generate dump.cp");
    */

    auto bl_Shop = lib::il2cpp_find_class(runtime->domain, "", "bl_Shop");
    if (bl_Shop != NULL)
    {
        auto ChangeWeapon = lib::il2cpp_find_method(bl_Shop, "ChangeWeapon", 5);
        if (ChangeWeapon != NULL)
            DobbyHook((void*)ChangeWeapon->methodPointer, (void*)_bl_Shop_ChangeWeapon, (void**)&bl_Shop_ChangeWeapon);

        auto AcceptPlayer = lib::il2cpp_find_method(bl_Shop, "AcceptPlayer", 0);
        if (AcceptPlayer != NULL)
            DobbyHook((void*)AcceptPlayer->methodPointer, (void*)_bl_Shop_AcceptPlayer, (void**)&bl_Shop_AcceptPlayer);

        auto Start = lib::il2cpp_find_method(bl_Shop, "Start", 0);
        if (Start != NULL)
            HOOK(Start, _bl_Shop_Start, bl_Shop_Start);

        // auto Update = lib::il2cpp_find_method(bl_Shop, "Update", 0);
        // if (Update != NULL)
            // HOOK(Update, _bl_Shop_Update, bl_Shop_Update);
    }

    {
        auto bl_AccountInfo = lib::il2cpp_find_class(runtime->domain, "", "bl_AccountInfo");
        if (bl_AccountInfo != NULL)
        {
            bl_AccountInfo_PlayFabPlayerID = lib::il2cpp_find_field(bl_AccountInfo, "PlayFabPlayerID");

            auto OnRegister = lib::il2cpp_find_method(bl_AccountInfo, "OnRegister", 1);
            if (OnRegister != NULL)
                DobbyHook((void*)OnRegister->methodPointer, (void*)_bl_AccountInfo_OnRegister, (void**)&bl_AccountInfo_OnRegister);
        }
    }

    {
        auto LateUpdate = lib::il2cpp_find_method(runtime->domain, "", "bl_TankFunctions", "LateUpdate", 0);
        if (LateUpdate != NULL)
            HOOK(LateUpdate, _bl_TankFunctions_LateUpdate, bl_TankFunctions_LateUpdate);
    }

    {
        auto get_reloadTime = lib::il2cpp_find_method(runtime->domain, "", "RTC_TankGunController", "]][][][][]]][[]][]][[[[]][[[[][[]]]][]][]]]][]]", 0);
        if (get_reloadTime != NULL)
            DobbyHook((void*)get_reloadTime->methodPointer, (void*)_RTC_TankGunController_get_reloadTime, (void**)&RTC_TankGunController_get_reloadTime);
    }

    auto PhotonView = lib::il2cpp_find_class(runtime->domain, "Photon.Pun", "PhotonView");
    if (PhotonView != NULL)
        PhotonView_RPC = (void(*)(uintptr_t, Il2CppString*, Il2CppObject*, Il2CppArray*))(libaddress + 0x338bfe4);

    DobbyHook((void *)(libaddress + 0x338bfe4), (void *)_PhotonView_RPCFCN, (void **)&PhotonView_RPCFCN);

    auto Application = lib::il2cpp_find_class(runtime->domain, "UnityEngine", "Application");
    if (Application != NULL)
    {
        auto Quit0 = lib::il2cpp_find_method(Application, "Quit", 0);
        if (Quit0 != NULL)
            DobbyHook((void *)Quit0->methodPointer, (void *)_Application_Quit, (void **)&Application_Quit);

        auto Quit1 = lib::il2cpp_find_method(Application, "Quit", 1);
        if (Quit1 != NULL)
            DobbyHook((void *)Quit1->methodPointer, (void *)_Application_Quit, (void **)&Application_Quit);
    }

    Il2CppClass* bl_PlayerSetup = lib::il2cpp_find_class(runtime->domain, "", "bl_PlayerSetup");
    if (bl_PlayerSetup != NULL)
    {
        auto Start = (MethodInfo*)lib::il2cpp_find_method(bl_PlayerSetup, "Start", 0);
        if (Start != NULL)
            HOOK(Start, _bl_PlayerSetup_Start, bl_PlayerSetup_Start);

        auto OnDestroy = lib::il2cpp_find_method(bl_PlayerSetup, "OnDestroy", 0);
        if (OnDestroy != NULL)
            HOOK(OnDestroy, _bl_PlayerSetup_OnDestroy, bl_PlayerSetup_OnDestroy);

        auto LateUpdate = lib::il2cpp_find_method(bl_PlayerSetup, "LateUpdate", 0);
        if (LateUpdate != NULL)
            HOOK(LateUpdate, _bl_PlayerSetup_LateUpdate, bl_PlayerSetup_LateUpdate);
    }

    auto PlayerNetwork = lib::il2cpp_find_class(runtime->domain, "", "PlayerNetwork");
    if (PlayerNetwork != NULL)
    {
        auto OnPhotonSerializeView = lib::il2cpp_find_method(PlayerNetwork, "OnPhotonSerializeView", 2);
        if (OnPhotonSerializeView != NULL)
            DobbyHook((void *)OnPhotonSerializeView->methodPointer, (void *)_PlayerNetwork_OnPhotonSerializeView, (void **)&PlayerNetwork_OnPhotonSerializeView);
    }

    GetPlayerCombinedInfoRequestParams_class = lib::il2cpp_find_class(runtime->domain, "PlayFab.ClientModels", "GetPlayerCombinedInfoRequestParams");
    LoginWithCustomIDRequest_class = lib::il2cpp_find_class(runtime->domain, "PlayFab.ClientModels", "LoginWithCustomIDRequest");

    auto PlayerCharacterController_LateUpdate_ptr = lib::il2cpp_find_method(runtime->domain, "", "PlayerCharacterController", "LateUpdate", 0);
    if (PlayerCharacterController_LateUpdate_ptr != NULL)
        HOOK(PlayerCharacterController_LateUpdate_ptr, _PlayerCharacterController_LateUpdate, PlayerCharacterController_LateUpdate);

    Room_SetCustomProperties = lib::il2cpp_find_method(runtime->domain, "Photon.Realtime", "Room", "SetCustomProperties", 3);

    // Hashtable
    Hashtable = lib::il2cpp_find_class(runtime->domain, "ExitGames.Client.Photon", "Hashtable");
    if (Hashtable != NULL)
    {
        Hashtable_set_Item = lib::il2cpp_find_method(Hashtable, "set_Item", 2);
        Hashtable_get_Item = lib::il2cpp_find_method(Hashtable, "get_Item", 1);
        Hashtable_ToString = lib::il2cpp_find_method(Hashtable, "ToString", 0);
    }

    // Player
    Player_SetCustomProperties = lib::il2cpp_find_method(runtime->domain, "Photon.Realtime", "Player", "SetCustomProperties", 3);

    auto PlayerShooter_Update_fcn = lib::il2cpp_find_method(runtime->domain, "", "PlayerShooter", "Update", 0);
    if (PlayerShooter_Update_fcn)
        HOOK(PlayerShooter_Update_fcn, _PlayerShooter_Update, PlayerShooter_Update);

    // auto BaseHealth_OnPhotonSerializeView_fcn = lib::il2cpp_find_method("", "PlayerHealth", "IIIIIIIIIIIIIIIII", 2);
    // if (BaseHealth_OnPhotonSerializeView_fcn != NULL)
        // DobbyHook((void *)BaseHealth_OnPhotonSerializeView_fcn->methodPointer, (void *)_PlayerHealth_TakeDamage, (void **)&PlayerHealth_TakeDamage);

    auto BaseManager = lib::il2cpp_find_class(runtime->domain, "", "BaseManager");
    if (BaseManager != NULL)
    {
        BaseManager_OnSpawnPlayer = lib::il2cpp_find_method(BaseManager, "OnSpawnPlayer", 0);

        auto Start = lib::il2cpp_find_method(BaseManager, "Start", 0);
        if (Start != NULL)
            HOOK(Start, _BaseManager_Start, BaseManager_Start);

        auto MovementLogicRPC = lib::il2cpp_find_method(BaseManager, "MovementLogicRPC", 1);
        if (MovementLogicRPC)
            HOOK(MovementLogicRPC, _BaseManager_MovementLogicRPC, BaseManager_MovementLogicRPC);

        /*
        auto MessageMain_fcn = lib::il2cpp_find_method(BaseManager, "MessageMain", 2);
        if (MessageMain_fcn)
            HOOK(MessageMain_fcn, _BaseManager_MessageMain, BaseManager_MessageMain);
        */

        // auto OnPlayerPropertiesUpdate = lib::il2cpp_find_method(BaseManager, "OnPlayerPropertiesUpdate", 2);
        // if (OnPlayerPropertiesUpdate)
            // DobbyHook((void *)OnPlayerPropertiesUpdate->methodPointer, (void *)_BaseManager_OnPlayerPropertiesUpdate, (void **)&BaseManager_OnPlayerPropertiesUpdate);
            // HOOK(OnPlayerPropertiesUpdate_fcn, _BaseManager_OnPlayerPropertiesUpdate, BaseManager_OnPlayerPropertiesUpdate);
    }

    auto PlayerPrefs = lib::il2cpp_find_class(runtime->domain, "UnityEngine", "PlayerPrefs");
    if (PlayerPrefs)
    {
        PlayerPrefs_SetString = lib::il2cpp_find_method(PlayerPrefs, "SetString", 2);

        PlayerPrefs_GetString = lib::il2cpp_find_method(PlayerPrefs, "GetString", 2);

        auto HasKey = lib::il2cpp_find_method(PlayerPrefs, "HasKey", 1);
        if (HasKey != NULL)
            DobbyHook((void *)HasKey->methodPointer, (void *)_PlayerPrefs_HasKey, (void **)&PlayerPrefs_HasKey);
    }

    auto CryptoInt3 = lib::il2cpp_find_method(runtime->domain, "", "CryptoInt3", ".ctor", 1);
    if (CryptoInt3 != NULL)
        CryptoInt3_CryptoInt3 = (void(*)(uintptr_t, int))CryptoInt3->methodPointer;

    auto CryptoInt = lib::il2cpp_find_method(runtime->domain, "", "CryptoInt", ".ctor", 1);
    if (CryptoInt != NULL)
        CryptoInt_CryptoInt = (void(*)(uintptr_t, int))CryptoInt->methodPointer;

    auto CryptoBool = lib::il2cpp_find_method(runtime->domain, "", "CryptoBool", ".ctor", 1);
    if (CryptoBool != NULL)
        CryptoBool_CryptoBool = (void(*)(uintptr_t, bool))CryptoBool->methodPointer;

    auto CryptoFloat = lib::il2cpp_find_method(runtime->domain, "", "CryptoFloat", ".ctor", 1);
    if (CryptoFloat != NULL)
        CryptoFloat_CryptoFloat = (void(*)(uintptr_t, float))CryptoFloat->methodPointer;

    ObscuredShort_class = lib::il2cpp_find_class(runtime->domain, "CodeStage.AntiCheat.ObscuredTypes", "ObscuredShort");


    auto ObscuredString = lib::il2cpp_find_method(runtime->domain, "CodeStage.AntiCheat.ObscuredTypes", "ObscuredString", ".ctor", 1);
    if (ObscuredString != NULL)
        ObscuredString_ObscuredString = (void(*)(uintptr_t, Il2CppString*))ObscuredString->methodPointer;

    auto ObscuredFloat = lib::il2cpp_find_method(runtime->domain, "CodeStage.AntiCheat.ObscuredTypes", "ObscuredFloat", ".ctor", 1);
    if (ObscuredFloat != NULL)
        ObscuredFloat_ObscuredFloat = (void(*)(uintptr_t, float))ObscuredFloat->methodPointer;

    auto ObscuredInt = lib::il2cpp_find_method(runtime->domain, "CodeStage.AntiCheat.ObscuredTypes", "ObscuredInt", ".ctor", 1);
    if (ObscuredInt != NULL)
        ObscuredInt_ObscuredInt = (void(*)(uintptr_t, int))ObscuredFloat->methodPointer;

    auto ObscuredBool = lib::il2cpp_find_method(runtime->domain, "CodeStage.AntiCheat.ObscuredTypes", "ObscuredBool", ".ctor", 1);
    if (ObscuredBool != NULL)
        ObscuredBool_ObscuredBool = (void(*)(uintptr_t, bool))ObscuredBool->methodPointer;

    auto PlayFabClientAPI = lib::il2cpp_find_class(runtime->domain, "PlayFab", "PlayFabClientAPI");
    if (PlayFabClientAPI != NULL)
    {
        auto LoginWithAndroidDeviceID = lib::il2cpp_find_method(PlayFabClientAPI, "LoginWithAndroidDeviceID", 5);
        if (LoginWithAndroidDeviceID)
            DobbyHook((void *)LoginWithAndroidDeviceID->methodPointer, (void *)_PlayFabClientAPI_LoginWithAndroidDeviceID, (void **)&PlayFabClientAPI_LoginWithAndroidDeviceID);
    }

    auto Transform = lib::il2cpp_find_class(runtime->domain, "UnityEngine", "Transform");
    if (Transform != NULL)
    {
        Transform_get_position = lib::il2cpp_find_method(Transform, "get_position", 0);
        Transform_set_position = lib::il2cpp_find_method(Transform, "set_position", 1);
        Transform_set_rotation = lib::il2cpp_find_method(Transform, "set_rotation", 1);
    }

    // Class
    Vector3_class = lib::il2cpp_find_class(runtime->domain, "UnityEngine", "Vector3");
    String_class = lib::il2cpp_find_class(runtime->domain, "System", "String");
    Single_class = lib::il2cpp_find_class(runtime->domain, "System", "Single");
    Object_class = lib::il2cpp_find_class(runtime->domain, "System", "Object");
    Int32 = lib::il2cpp_find_class(runtime->domain, "System", "Int32");
    Int16 = lib::il2cpp_find_class(runtime->domain, "System", "Int16");
    Byte = lib::il2cpp_find_class(runtime->domain, "System", "Byte");
    auto IntPtr = lib::il2cpp_find_class(runtime->domain, "System", "IntPtr");

    // bl_PlayerCanvas
    bl_PlayerCanvas_get_Instance = lib::il2cpp_find_method(runtime->domain, "", "bl_PlayerCanvas", "get_Instance", 0);
    bl_PlayerCanvas_OnChangeWeapon = lib::il2cpp_find_method(runtime->domain, "", "bl_PlayerCanvas", "OnChangeWeapon", 1);

    // Type
    Type_GetType = lib::il2cpp_find_method(runtime->domain, "System", "Type", "GetType", 1);

    // Resources
    Resources_FindObjectsOfTypeAll = lib::il2cpp_find_method(runtime->domain, "UnityEngine", "Resources", "FindObjectsOfTypeAll", 1);
    Resources_Load = lib::il2cpp_find_method(runtime->domain, "UnityEngine", "Resources", "Load", 1);

    // Object
    Object_FindObjectsOfType = lib::il2cpp_find_method(runtime->domain, "UnityEngine", "Object", "FindObjectsOfType", 1);
    Object_Instantiate = lib::il2cpp_find_method(runtime->domain, "UnityEngine", "Object", "Instantiate", 1);
    Object_DestroyImmediate = lib::il2cpp_find_method(runtime->domain, "UnityEngine", "Object", "DestroyImmediate", 1);
    Object_Destroy = lib::il2cpp_find_method(runtime->domain, "UnityEngine", "Object", "Destroy", 1);

    Component_get_gameObject = lib::il2cpp_find_method(runtime->domain, "UnityEngine", "Component", "get_gameObject", 0);
    Component_get_transform = lib::il2cpp_find_method(runtime->domain, "UnityEngine", "Component", "get_transform", 0);
    Component_GetComponent = lib::il2cpp_find_method(runtime->domain, "UnityEngine", "Component", "GetComponent", 1);

    // GameObject
    auto GameObject_CreatePrimitive = lib::il2cpp_find_method(runtime->domain, "UnityEngine", "GameObject", "CreatePrimitive", 1);
    auto GameObject_AddComponent = lib::il2cpp_find_method(runtime->domain, "UnityEngine", "GameObject", "AddComponent", 1);
    GameObject_GetComponent = lib::il2cpp_find_method(runtime->domain, "UnityEngine", "GameObject", "GetComponent", 1);

    // SceneManager
    SceneManager_GetActiveScene = lib::il2cpp_find_method(runtime->domain, "UnityEngine.SceneManagement", "SceneManager", "GetActiveScene", 0);
    SceneManager_LoadScene = lib::il2cpp_find_method(runtime->domain, "UnityEngine.SceneManagement", "SceneManager", "LoadScene", 1);
    auto SceneManager_add_sceneLoaded = lib::il2cpp_find_method(runtime->domain, "UnityEngine.SceneManagement", "SceneManager", "add_sceneLoaded", 1);

    auto CallAnticCheatCheck_Method = lib::il2cpp_find_method(runtime->domain, "", "IIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIII", "IIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIII", 0);
    DobbyHook((void *)(CallAnticCheatCheck_Method->methodPointer), (void *)_CallAnticCheatCheck, (void **)&CallAnticCheatCheck);

    auto RequestIntegrityToken_Start_Method = lib::il2cpp_find_method(runtime->domain, "", "RequestIntegrityToken", "Start", 0);
    if (RequestIntegrityToken_Start_Method != NULL)
    {
        // DobbyHook((void *)(RequestIntegrityToken_Start_Method->methodPointer), (void *)_CallAnticCheatCheck, (void **)&CallAnticCheatCheck);
        // DobbyHook((void *)RequestIntegrityToken_Start_Method->methodPointer, (void *)_RequestIntegrityToken_Start, (void **)&RequestIntegrityToken_Start);
    }

    // PhotonNetwork
    PhotonNetwork_get_CurrentRoom = lib::il2cpp_find_method(runtime->domain, "Photon.Pun", "PhotonNetwork", "get_CurrentRoom", 0);
    PhotonNetwork_get_LocalPlayer = lib::il2cpp_find_method(runtime->domain, "Photon.Pun", "PhotonNetwork", "get_LocalPlayer", 0);
    PhotonNetwork_get_PlayerList = lib::il2cpp_find_method(runtime->domain, "Photon.Pun", "PhotonNetwork", "get_PlayerList", 0);
    PhotonNetwork_Instantiate = lib::il2cpp_find_method(runtime->domain, "Photon.Pun", "PhotonNetwork", "Instantiate", 5);

    auto PhotonNetwork = lib::il2cpp_find_class(runtime->domain, "Photon.Pun", "PhotonNetwork");
    if (PhotonNetwork != NULL)
    {

        PhotonNetwork_get_AppVersion = lib::il2cpp_find_method(PhotonNetwork, "get_AppVersion", 0);

        PhotonNetwork_get_InRoom = lib::il2cpp_find_method(PhotonNetwork, "get_InRoom", 0);

        PhotonNetwork_RaiseEventInternal = lib::il2cpp_find_method(PhotonNetwork, "RaiseEventInternal", 4);
        if (PhotonNetwork_RaiseEventInternal != NULL)
            DobbyHook((void*)PhotonNetwork_RaiseEventInternal->methodPointer, (void*)_RaiseEvent, (void**)&RaiseEvent);

        auto ConnectUsingSettings = lib::il2cpp_find_method(runtime->domain, "Photon.Pun", "PhotonNetwork", "ConnectUsingSettings", 2);
        if (ConnectUsingSettings)
            DobbyHook((void *)ConnectUsingSettings->methodPointer, (void *)_PhotonNetwork_ConnectUsingSettings, (void **)&PhotonNetwork_ConnectUsingSettings);
    }

    // auto UnityAction = lib::il2cpp_find_class("UnityEngine.Events", "UnityAction");
    // if (UnityAction != NULL)
    // {
    //     auto actor = lib::il2cpp_find_method(UnityAction, ".ctor", 2);
    //
    //     auto nu = il2cpp_object_new(Object_class);
    //     auto action = il2cpp_object_new(UnityAction);
    //     invoke<Il2CppObject*>(actor, action, nu, il2cpp_value_box(IntPtr, (void*)&MySceneLoadedCallback));
    //
    //     invoke<Il2CppObject*>(SceneManager_add_sceneLoaded, NULL, action);
    // }
}

/*
#include <sys/stat.h>
uint32_t filter_method_il2cpp_domain_get(uint32_t address, uint8_t* buffer, uint8_t* bytearray, size_t size)
{
	for (size_t i = 0; i < size; i += 4)
	{
		uint32_t instr = *reinterpret_cast<uint32_t *>(bytearray + i);
		if (!(IS_BL(instr)))
			continue;

        Branch branch = pattern_load_b(instr);

		return (address + (uint32_t)i) + 8 + branch.offset;
	}

	return 0x0;
}

uint32_t scan_il2cpp_domain_get(uint32_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
	size_t buffer_size = size + (4 * 100);

	uint8_t pattern[] = { 0x0C, 0x40, 0x96, 0xE5, 0x10, 0x60, 0x86, 0xE2, 0x94, 0xA0, 0xFE, 0xEB };

	uint32_t offset = pattern_scan(buffer + address , buffer_size, pattern, "xxxxxxxx????", filter_method_il2cpp_domain_get);
	if (!offset)
		return 0x0;

	return address + offset;
}

// il2cpp_thread_current
uint32_t scan_method_il2cpp_thread_current(uint32_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
	size_t buffer_size = size + (4 * 10);

	uint8_t pattern[] = { 0x08, 0x00, 0x9F, 0xE5, 0x00, 0x00, 0x9F, 0xE7, 0x00, 0x00, 0x90, 0xE5 };
	
	for (size_t i = 0; i < size; i += 4)
	{
		uint32_t instr = *reinterpret_cast<uint32_t*>(byearray + i);

		if (!(IS_BL(instr)))
			continue;

		Branch branch = pattern_load_b(instr);

		return (address + (uint32_t)i) + 8 + branch.offset;
	}
	
	return 0x0;
}

// il2cpp_thread_attach
uint32_t scan_il2cpp_thread_attach(uint32_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
	size_t stream_size = 4 * 14;

	std::vector<uint8_t> pattern = { 0x70, 0x40, 0x2D, 0xE9, 0x00, 0x40, 0xA0, 0xE1};

	size_t buffer_size = pattern.size() * (4 * 100);

	for (size_t i = 0; i < stream_size; i+=4)
	{
		uint32_t instr = *reinterpret_cast<uint32_t*>(buffer + (address + i));

		if (!(IS_BL(instr)))
			continue;

		Branch branch = pattern_load_b(instr);

		uint32_t offset = (address + (uint32_t)i) + 8 + branch.offset;

		uint32_t isOk = pattern_scan(buffer + offset, buffer_size, pattern.data(), "xxxxxxxx", NULL);
		if (isOk)
			return offset;
	}

	return 0x0;
}

// il2cpp_domain_get_assemblies
uint32_t scan_il2cpp_domain_get_assemblies(uint32_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
	std::vector<uint8_t> pattern = { 0x04, 0x00, 0x9F, 0xE5, 0x00, 0x00, 0x8F, 0xE0, 0x1E, 0xFF, 0x2F, 0xE1, 0x04, 0xEA, 0xAC, 0x05 };

	size_t buffer_size = pattern.size() + (4 * 4);

	size_t size_func = size + (4 * 2);
	for (size_t i = 0; i < size_func; i += 4)
	{
		uint32_t instr = *reinterpret_cast<uint32_t*>(buffer + (address + i));
		if (!(IS_BL(instr)))
			continue;

		Branch branch = pattern_load_b(instr);

		uint32_t offset = (address + i) + 8 + branch.offset;

		uint32_t isOk = pattern_scan(buffer + ((address + i) + branch.offset), buffer_size, pattern.data(), "xxxxxxxxxxxx", NULL);
		if (isOk)
			return address;
	}

	return 0;
}

uint32_t scan_il2cpp_image_get_class(uint32_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
	std::vector<uint8_t> pattern = { 0xD2, 0xD5, 0x00, 0xEA };
	std::vector<uint8_t> pattern2 = { 0x18, 0x00, 0x90, 0xE5, 0x00, 0x00, 0x90, 0xE5 };

	size_t buffer_size = pattern.size() + (4 * 1);

	size_t size_func = size + (4 * 2);
	for (size_t i = 0; i < size_func; i += 4)
	{
		uint32_t instr = *reinterpret_cast<uint32_t*>(buffer + (address + i));
		if (!(IS_BL(instr)))
			continue;

		Branch branch = pattern_load_b(instr);

		// next block method
		uint32_t offset = (address + i) + 8 + branch.offset;

		uint32_t instr2 = *reinterpret_cast<uint32_t*>(buffer + offset);
		if (!(IS_B(instr2)))
			continue;

		Branch branch2 = pattern_load_b(instr2);

		uint32_t offset2 = offset + 8 + branch2.offset;

		uint32_t found = address;
		for (size_t j = 0; j < pattern2.size(); j++)
		{
			if (buffer[offset2 + j] != pattern2[j])
			{
				found = 0x0;
				break;
			}
		}

		if (!found)
			continue;

        return found;
	}

	return 0;
}

uint32_t scan_il2cpp_class_get_fields(uint32_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
	uint8_t bl_found = 0;

	size_t func_size_expanded = size + (4 * 11);
	for (size_t i = 0; i < func_size_expanded; i++)
	{
		uint32_t instr = *reinterpret_cast<uint32_t*>(buffer + (address + i));
		if (!(IS_BL(instr)))
			continue;

		if (bl_found > 0)
			return 0x0;
		bl_found++;

		Branch branch = pattern_load_b(instr);

		return (address + (uintptr_t)i) + 8 + branch.offset;
	}

	return 0;
}

uint32_t scan_il2cpp_class_get_methods(uint32_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
	size_t func_size_expanded = size + (4 * 2);
	for (size_t i = 0; i < func_size_expanded; i++)
	{
		uint32_t instr = *reinterpret_cast<uint32_t*>(buffer + (address + i));
		if (!(IS_BL(instr)))
			continue;

		Branch branch = pattern_load_b(instr);

		return (address + (uintptr_t)i) + 8 + branch.offset;
	}

	return 0;
}

uint32_t scan_il2cpp_type_get_object(uint32_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
	return address;
}

uint32_t scan_il2cpp_class_from_il2cpp_type(uint32_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
	return address;
}

uint32_t scan_il2cpp_class_get_method_from_name(uint32_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
	return address;
}

uint32_t scan_il2cpp_runtime_invoke(uint32_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
	return address;
}

uint32_t scan_il2cpp_value_box(uint32_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
    uint8_t foundcount = 0;

    size_t func_size_expanded = size + (4 * 5);
    for (size_t i=0;i<func_size_expanded;i+=4)
    {
        uint32_t instr = *reinterpret_cast<uint32_t*>(buffer + (address + i));
        if (!(IS_BL(instr)))
            continue;

        if (foundcount == 0)
        {
            foundcount++;
            continue;
        }


        Branch branch = pattern_load_b(instr);

        uint32_t offset = (address + i) + 8 + branch.offset;

        return offset;
    }
	return 0x0;
}

uint32_t scan_il2cpp_init(uint32_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
    return address;
}


uint32_t scan_il2cpp_string_new(uint32_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
    std::vector<uint8_t> pattern = { 0xf0, 0x4b, 0x2d, 0xe9, 0x08, 0xd0, 0x4d, 0xe2, 0x02, 0x60, 0x81, 0xe0, 0x04, 0x40, 0x8d, 0xe2, 0x00, 0x90, 0xa0, 0xe1 };
    
    size_t func_size_expanded = size + (4 * 10);
    for (size_t i=0;i<func_size_expanded;i+=4)
    {
        uint32_t instr = *reinterpret_cast<uint32_t*>(buffer + (address + i));
        if (!(IS_BL(instr)))
            continue;

        Branch branch = pattern_load_b(instr);

        uint32_t offset = (address + i) + 8 + branch.offset;

        uint8_t found = 1;

        for (size_t j=0;j<pattern.size();j++)
        {
            if (buffer[offset + j] != pattern[j])
            {
                found = 0;
                break;
            }
        }

        if (found)
            return address;
    }
    return 0x0;
}

uint32_t scan_il2cpp_object_new(uint32_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
    return address;
}

uint32_t scan_il2cpp_method_get_param_name(uint32_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
    std::vector<uint8_t> pattern { 0x2f, 0x20, 0xd0, 0xe5, 0x00, 0x10, 0xa0, 0xe1, 0x00, 0x00, 0xa0, 0xe3 };

    uint8_t fcount = 0;

    size_t func_size_expanded = size + (4 * 6);
    for (size_t i=0;i<func_size_expanded;i++)
    {
        uint32_t instr = *reinterpret_cast<uint32_t*>(buffer + (address + i));
        if (!(IS_BL(instr)))
            continue;

        if (fcount < 1)
        {
            fcount++;
            continue;
        }

        Branch branch = pattern_load_b(instr);

        uint32_t offset = (address + i) + 8 + branch.offset;

        uint8_t found = 1;
        for (size_t j=0;j<pattern.size();j++)
        {
            if (buffer[offset + j] != pattern[j])
            {
                found = 0;
                break;
            }
        }

        if (found)
            return address;
    }
    return 0x0;
}

uintptr_t scan_il2cpp_array_new(uintptr_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
	std::vector<uint8_t> pattern = { 0x00, 0x20, 0xA0, 0xE3 };

	size_t funsize = size + (4 * 4);
	for (size_t i = 0; i < funsize; i++)
	{
		uint32_t instr = *reinterpret_cast<uint32_t*>(buffer + (address + i));
		if (!(IS_BL(instr)))
			continue;

		Branch branch = pattern_load_b(instr);

		uintptr_t offset = (address + i) + 8 + branch.offset;

		uintptr_t found = address;
		for (size_t j = 0; j < pattern.size(); j++)
		{
			if (buffer[offset + j] != pattern[j])
			{
				found = 0x0;
				break;
			}
		}

		if (found)
            return address;
	}

	return 0x0;
}

uintptr_t scan_il2cpp_field_static_get_value(uintptr_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
	std::vector<uint8_t> pattern = { 0x00, 0x20, 0xA0, 0xE3 };

	for (size_t i = 0; i < size; i++)
	{
		uint32_t instr = *reinterpret_cast<uint32_t*>(buffer + (address + i));
		if (!(IS_BL(instr)))
			continue;

		Branch branch = pattern_load_b(instr);

		uintptr_t offset = (address + i) + 8 + branch.offset;

		uintptr_t found = address;
		for (size_t j = 0; j < pattern.size(); j++)
		{
			if (buffer[offset + j] != pattern[j])
			{
				found = 0x0;
				break;
			}
		}

		if (found)
            return offset;
	}
	return 0x0;
}

uintptr_t scan_il2cpp_thread_detach(uintptr_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
	std::vector<uint8_t> pattern = { 0x10, 0x40, 0x2D, 0xE9 };

	for (size_t i = 0; i < size; i+=4)
	{
		uint32_t instr = *reinterpret_cast<uint32_t*>(buffer + (address + i));
		if (!(IS_BL(instr)))
			continue;

		Branch branch = pattern_load_b(instr);

		uintptr_t offset = (address + i) + 8 + branch.offset;

		uintptr_t found = address;
		for (size_t j = 0; j < pattern.size(); j++)
		{
			if (buffer[offset + j] != pattern[j])
			{
				found = 0x0;
				break;
			}
		}

		if (found)
            return address;
	}
	
	return 0x0;
}

uint32_t scan_il2cpp_object_get_virtual_method(uint32_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
	std::vector<uint8_t> pattern = { 0x70, 0x40, 0x2D, 0xE9, 0x01, 0x60, 0xA0, 0xE1 };

	size_t funcexpanded = size + (4 * 17);
	for (size_t i = 0; i < funcexpanded; i+=4)
	{
		uint32_t instr = *reinterpret_cast<uint32_t*>(buffer + (address + i));
		if (!(IS_BL(instr)))
			continue;

		Branch branch = pattern_load_b(instr);
		if (!branch.L)
			continue;

		uintptr_t offset = (address + i) + 8 + branch.offset;
		
		uintptr_t found = offset;
		for (size_t j = 0; j < pattern.size(); j++)
		{
			if (buffer[offset + j] != pattern[j])
			{
				found = 0x0;
				break;
			}
		}

		if (found)
			return found;
	}
	
	return 0x0;
}

uint32_t scan_il2cpp_field_static_set_value(uint32_t address, uint8_t* buffer, uint8_t* byearray, size_t size)
{
	std::vector<uint8_t> pattern = { 0x30, 0x48, 0x2D, 0xE9 };

	for (size_t i = 0; i < size; i+=4)
	{
		uint32_t instr = *reinterpret_cast<uint32_t*>(buffer + (address + i));

		uint32_t op = (instr >> 25) & 0x7;
		if (op != 0b101)
			continue;

		Branch branch = pattern_load_b(instr);

		uint32_t offset = (address + i) + 8 + branch.offset;

		uintptr_t found = offset;
		for (size_t j = 0; j < pattern.size(); j++)
		{
			if (buffer[offset + j] != pattern[j])
			{
				found = 0x0;
				break;
			}
		}

		if (found)
			return address;
	}
	
	return 0x0;
}
*/
static void il2cpp_find_offset(uint8_t* buffer, size_t lenght)
{
    /*
    {
        const char* fun_hex = "\x70\x40\x2D\xE9\x00\x50\xA0\xE1\x08\x00\x90\xE5\x01\x40\xA0\xE1\x00\x00\x00\x00 xxxxxxxxxxxxxxxx????";

        Offset.il2cpp_field_static_set_value = find_pattern(buffer, lenght,
            fun_hex,
            scan_il2cpp_field_static_set_value);

        if (Offset.il2cpp_field_static_set_value)
        {
            LOGD("il2cpp_field_static_set_value: %X\n", Offset.il2cpp_field_static_set_value);
        }
    }

    {
        const char* fun_hex = "\xF0\x4B\x2D\xE9\x08\xD0\x4D\xE2\x00\x40\xA0\xE1 xxxxxxxxxxxx";

        Offset.il2cpp_object_get_virtual_method = find_pattern(buffer, lenght,
            fun_hex,
            scan_il2cpp_object_get_virtual_method);

        if (Offset.il2cpp_object_get_virtual_method)
        {
            LOGD("il2cpp_object_get_virtual_method: %X\n", Offset.il2cpp_object_get_virtual_method);
        }
    }
    {
        const char* fun_hex = "\x00\x48\x2D\xE9\x00\x10\xA0\xE3\x00\x00\x00\x00\x00\x48\xBD\xE8 xxxxxxxx????xxxx";

        Offset.il2cpp_thread_detach = find_pattern(buffer, lenght,
            fun_hex,
            scan_il2cpp_thread_detach);

        if (Offset.il2cpp_thread_detach)
        {
            LOGD("il2cpp_thread_detach: %X\n", Offset.il2cpp_thread_detach);
        }
    }
    {
        const char* fun_hex = "\x00\x00\xA0\xE3\x04\x10\x8D\xE2\x04\x00\x8D\xE5\x05\x00\xA0\xE1\x00\x00\x00\x00 xxxxxxxxxxxxxxxx????";

        Offset.il2cpp_field_static_get_value = find_pattern(buffer, lenght,
            fun_hex,
            scan_il2cpp_field_static_get_value);

        if (Offset.il2cpp_field_static_get_value)
        {
            LOGD("il2cpp_field_static_get_value: %X\n", Offset.il2cpp_field_static_get_value);
        }
    }

    {
        const char* fun_hex = "\x10\x40\x2D\xE9\x01\x40\xA0\xE1\x01\x10\xA0\xE3 xxxxxxxxxxxx";

        Offset.il2cpp_array_new = find_pattern(buffer, lenght,
            fun_hex,
            scan_il2cpp_array_new);

        if (Offset.il2cpp_array_new)
        {
            LOGD("il2cpp_array_new: %X\n", Offset.il2cpp_array_new);
        } 

    }

    // il2cpp_method_get_param_name
    {
        const char* fun_hex = "\x30\x48\x2d\xe9\x10\xd0\x4d\xe2\x01\x40\xa0\xe1\x2e\x10\xd0\xe5\x00\x50\xa0\xe3\x04\x00\x51\xe1\x0b\x00\x00\x9a\x2f\x10\xd0\xe5\x02\x00\x11\xe3\x00\x00\x00\x0a xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx";

        Offset.il2cpp_method_get_param_name = find_pattern(buffer, lenght,
            fun_hex,
            scan_il2cpp_method_get_param_name);

        if (Offset.il2cpp_method_get_param_name)
        {
            LOGI("il2cpp_method_get_param_name: %X\n", Offset.il2cpp_method_get_param_name);
        }
    }

    // il2cpp_object_new
    {
        const char* fun_hex = "\xF0\x48\x2D\xE9\x00\x40\xA0\xE1\xFC\x7A\xFF\xEB\x30\x00\x94\xE5 xxxxxxxx????xxxx";

        Offset.il2cpp_object_new = find_pattern(buffer, lenght,
            fun_hex,
            scan_il2cpp_object_new);

        if (Offset.il2cpp_object_new)
        {
            LOGI("il2cpp_object_new: %X\n", Offset.il2cpp_object_new);
        }
    }
    
    // il2cpp_string_new
    {
        const char* fun_hex = "\x10\x40\x2d\xe9\x00\x40\xa0\xe1\xe7\xa0\x6c\xeb\x00\x10\xa0\xe1\x04\x00\xa0\xe1 xxxxxxxx????xxxxxxxx";

        Offset.il2cpp_string_new = find_pattern(buffer, lenght,
            fun_hex,
            scan_il2cpp_string_new);

        if (Offset.il2cpp_string_new)
        {
            LOGI("il2cpp_string_new: %X\n", Offset.il2cpp_string_new);
        }
    }

    // il2cpp_init
    {
        const char* fun_hex = "\x10\x40\x2d\xe9\x18\x10\x9f\xe5\x00\x40\xa0\xe1\x06\x00\xa0\xe3\x01\x10\x8f\xe0 xxxxxxxxxxxxxxxxxxxx";

        Offset.il2cpp_init = find_pattern(buffer, lenght,
            fun_hex,
            scan_il2cpp_init);

        if (Offset.il2cpp_init)
        {
            LOGI("il2cpp_init: %X\n", Offset.il2cpp_init);
        }
    }

    // il2cpp_value_box
    {
        const char* fun_hex = "\x00\x48\x2d\xe9\x08\xd0\x4d\xe2\x08\x00\x90\xe5\x01\x10\xa0\xe3\x04\x30\x8d\xe5 xxxxxxxxxxxxxxxxxxxx";

        Offset.il2cpp_value_box = find_pattern(buffer, lenght,
            fun_hex,
            scan_il2cpp_value_box);

        if (Offset.il2cpp_value_box)
        {
            LOGI("il2cpp_value_box: %X\n", Offset.il2cpp_value_box);
        }
    }

    // il2cpp_runtime_invoke
    {
        const char* fun_hex = "\xf0\x48\x2d\xe9\x00\x00\x53\xe3\x00\x70\xa0\xe1\x03\x40\xa0\xe1\x00\x00\xa0\x13 xxxxxxxxxxxxxxxxxxxx";

        Offset.il2cpp_runtime_invoke = find_pattern(buffer, lenght,
            fun_hex,
            scan_il2cpp_runtime_invoke);

        if (Offset.il2cpp_runtime_invoke)
        {
            LOGI("il2cpp_runtime_invoke: %X\n", Offset.il2cpp_runtime_invoke);
        }
    }

    // il2cpp_class_get_method_from_name
    {
        const char* fun_hex = "\xf0\x4f\x2d\xe9\x0c\xd0\x4d\xe2\x03\x90\xa0\xe1\x02\x50\xa0\xe1\x01\x60\xa0\xe1 xxxxxxxxxxxxxxxxxxxx";

        Offset.il2cpp_class_get_method_from_name = find_pattern(buffer, lenght,
            fun_hex,
            scan_il2cpp_class_get_method_from_name);

        if (Offset.il2cpp_class_get_method_from_name)
        {
            LOGI("il2cpp_class_get_method_from_name: %X\n", Offset.il2cpp_class_get_method_from_name);
        }
    }

    // il2cpp_type_get_name
    {
        const char* fun_hex = "\x70\x40\x2d\xe9\x04\x60\x90\xe5\x00\x40\xa0\xe1\x01\x50\xa0\xe1\x56\x08\xe7\xe7 xxxxxxxxxxxxxxxxxxxx";

        Offset.il2cpp_class_from_il2cpp_type = find_pattern(buffer, lenght,
            fun_hex,
            scan_il2cpp_class_from_il2cpp_type);

        if (Offset.il2cpp_class_from_il2cpp_type)
        {
            LOGI("il2cpp_class_from_il2cpp_type: %X\n", Offset.il2cpp_class_from_il2cpp_type);
        }
    }

    // il2cpp_type_get_object
    {
        const char* fun_hex = "\x00\x48\x2D\xE9\x08\xD0\x4D\xE2\x04\x00\x8D\xE5\x00\x00\xA0\xE3\x00\x00\x8D\xE5 xxxxxxxxxxxxxxxxxxxx";

        Offset.il2cpp_type_get_object = find_pattern(buffer, lenght,
            fun_hex,
            scan_il2cpp_type_get_object);

        if (Offset.il2cpp_type_get_object)
        {
            LOGI("il2cpp_type_get_object: %X\n", Offset.il2cpp_type_get_object);
        }
    }

    // il2cpp_class_get_methods
    {
        const char* fun_hex = "\xF0\x41\x2D\xE9\x08\xD0\x4D\xE2\x04\x10\x8D\xE2\x00\x80\xA0\xE3\x00\x50\xA0\xE1 xxxxxxxxxxxxxxxxxxxx";

        Offset.il2cpp_class_get_methods = find_pattern(buffer, lenght,
            fun_hex,
            scan_il2cpp_class_get_methods);

        if (Offset.il2cpp_class_get_methods)
        {
            LOGI("il2cpp_class_get_methods: %X\n", Offset.il2cpp_class_get_methods);
        }
    }

    // il2cpp_class_get_fields
    {
        const char* fun_hex = "\xF0\x47\x2D\xE9\x08\xD0\x4D\xE2\x00\x80\xA0\xE1\x00\x00\x90\xE5\x00\x60\xA0\xE3 xxxxxxxxxxxxxxxxxxxx";

        Offset.il2cpp_class_get_fields = find_pattern(buffer, lenght,
            fun_hex,
            scan_il2cpp_class_get_fields);

        if (Offset.il2cpp_class_get_fields)
        {
            LOGI("il2cpp_class_get_fields: %X\n", Offset.il2cpp_class_get_fields);
        }
    }

	// il2cpp_image_get_class
	{
		const char* fun_hex = "\x00\x48\x2D\xE9\x00\x00\x00\xEB\x00\x48\xBD\xE8\x00\x00\x00\xEA xxxx???xxxxx???x";

		Offset.il2cpp_image_get_class = find_pattern(buffer, lenght,
			fun_hex,
			scan_il2cpp_image_get_class);

		if (Offset.il2cpp_image_get_class)
		{
			LOGI("il2cpp_image_get_class: %X\n", Offset.il2cpp_image_get_class);
		}
	}

    // il2cpp_domain_get
    {
        const char* fun_hex = "\xF0\x4B\x2D\xE9\x9C\x70\x9F\xE5\x00\x90\xA0\xE1\x07\x70\x9F\xE7\x00\x00\x57\xE3 xxxxxxxxxxxxxxxxxxxx";

        Offset.il2cpp_domain_get = find_pattern(buffer, lenght,
                                                   fun_hex,
                                                   scan_il2cpp_domain_get);

        if (Offset.il2cpp_domain_get)
        {
            LOGI("il2cpp_domain_get: %X\n", Offset.il2cpp_domain_get);
        }
    }


    // il2cpp_thread_current
    {
        const char* fun_hex = "\x10\x40\x2D\xE9\x00\x40\xA0\xE1\x00\x00\x00\x00\x00\x00\x84\xE5 xxxxxxxx????xxxx";

        // il2cpp_domain_get
        Offset.il2cpp_thread_current = find_pattern(buffer, lenght,
                                                       fun_hex,
                                                       scan_method_il2cpp_thread_current);

        if (Offset.il2cpp_thread_current)
        {
            LOGI("il2cpp_thread_current: %X\n", Offset.il2cpp_thread_current);
        }
    }

    // il2cpp_thread_attach
    {
        const char* fun_hex = "\x10\x40\x2D\xE9\x00\x40\xA0\xE1\x2C\x00\x9F\xE5\x00\x10\xA0\xE3\x00\x00\x9F\xE7\x00\x10\x84\xE5\x00\x00\x90\xE5 xxxxxxxxxxxxxxxxxxxxxxxxxxxx";

        Offset.il2cpp_thread_attach = find_pattern(buffer, lenght,
                                                      fun_hex,
                                                      scan_il2cpp_thread_attach);

        if (Offset.il2cpp_thread_attach)
        {
            LOGI("il2cpp_thread_attach: %X\n", Offset.il2cpp_thread_attach);
        }
    }

    // il2cpp_domain_get_assemblies
    {
        const char* fun_hex = "\x10\x40\x2D\xE9\x01\x40\xA0\xE1\x00\x00\x00\x00 xxxxxxxx????";

        Offset.il2cpp_domain_get_assemblies = find_pattern(buffer, lenght,
                                                              fun_hex,
                                                              scan_il2cpp_domain_get_assemblies);

        if (Offset.il2cpp_domain_get_assemblies)
        {
            LOGI("il2cpp_domain_get_assemblies: %X\n", Offset.il2cpp_domain_get_assemblies);
        }
    }
    */
    Offset.il2cpp_field_static_set_value = 0xECF754;
    Offset.il2cpp_object_get_virtual_method = 0xEE0FD8;
    Offset.il2cpp_thread_detach = 0xEAA718;
    Offset.il2cpp_field_static_get_value = 0xECF6B4;
    Offset.il2cpp_array_new = 0xEE085C;
    Offset.il2cpp_method_get_param_name = 0xEA9778;
    Offset.il2cpp_object_new = 0xEE11B8;
    Offset.il2cpp_string_new = 0xED9CC0;
    Offset.il2cpp_init = 0xEAD570;
    Offset.il2cpp_value_box = 0xEE0DDC;
    Offset.il2cpp_runtime_invoke = 0xED14D4;
    Offset.il2cpp_class_get_method_from_name = 0xE741A8;
    Offset.il2cpp_class_from_il2cpp_type = 0xE73480;
    Offset.il2cpp_type_get_object = 0xEE2B0C;
    Offset.il2cpp_class_get_methods = 0xE7406C;
    Offset.il2cpp_class_get_fields = 0xE73D9C;
    Offset.il2cpp_image_get_class = 0xEB7A3C;
    Offset.il2cpp_domain_get = 0xEA63CC;
    Offset.il2cpp_thread_current = 0xEA64C4;
    Offset.il2cpp_thread_attach = 0xEAA674;
    Offset.il2cpp_domain_get_assemblies = 0xEADC50;
}

static void il2cpp_find_api(const char* path)
{
    il2cpp_find_offset(nullptr, 0);
    /*
    size_t lenght;
    uint8_t* buffer = pattern_load(path, &lenght);
    if (buffer == NULL)
    {
        LOGE("[!] Fail to load il2cpp: %s", strerror(errno));
        return;
    }

    il2cpp_find_offset(buffer, lenght);

    pattern_unload(buffer);
    */
}

#include <android/input.h>

jboolean (*nativeInjectEvent)(JNIEnv*, jobject, jobject, jint);
jboolean _nativeInjectEvent(JNIEnv* env, jobject instance, jobject event, jint aa)
{
    if (!nativeInjectEvent)
        return JNI_FALSE;

    static jclass motionEventClass = (jclass)env->NewGlobalRef(env->FindClass("android/view/MotionEvent"));
    
    if (!env->IsInstanceOf(event, motionEventClass))
        return JNI_FALSE;

    static jmethodID id_getActionMasked = env->GetMethodID(motionEventClass, "getActionMasked", "()I");
    static jmethodID id_getX = env->GetMethodID(motionEventClass, "getX", "(I)F");           // Requer índice do ponteiro
    static jmethodID id_getY = env->GetMethodID(motionEventClass, "getY", "(I)F");           // Requer índice do ponteiro
    static jmethodID id_getPointerCount = env->GetMethodID(motionEventClass, "getPointerCount", "()I");
    static jmethodID id_getButtonState = env->GetMethodID(motionEventClass, "getButtonState", "()I");
    static jmethodID id_getAxisValue = env->GetMethodID(motionEventClass, "getAxisValue", "(II)F");

    if (s_InitializeGUI && event)
    {
        ImGuiIO& io = ImGui::GetIO();

        std::lock_guard<std::mutex> lock(imgui_input_mutex);
        int action = env->CallIntMethod(event, id_getActionMasked);
        switch (action)
        {
            case AMOTION_EVENT_ACTION_DOWN:
            case AMOTION_EVENT_ACTION_UP:
            {
                float x = env->CallFloatMethod(event, id_getX, 0);
                float y = env->CallFloatMethod(event, id_getY, 0);

                io.AddMousePosEvent(x, y);
                io.AddMouseButtonEvent(0, action == AMOTION_EVENT_ACTION_DOWN);
                io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
                break;
            }
            case AMOTION_EVENT_ACTION_BUTTON_PRESS:
            case AMOTION_EVENT_ACTION_BUTTON_RELEASE:
            {
                int32_t button_state = env->CallIntMethod(event, id_getButtonState);
                io.AddMouseButtonEvent(0, (button_state & AMOTION_EVENT_BUTTON_PRIMARY) != 0);
                io.AddMouseButtonEvent(1, (button_state & AMOTION_EVENT_BUTTON_SECONDARY) != 0);
                io.AddMouseButtonEvent(2, (button_state & AMOTION_EVENT_BUTTON_TERTIARY) != 0);
                io.AddMouseSourceEvent(ImGuiMouseSource_Mouse);
                break;
            }
            case AMOTION_EVENT_ACTION_HOVER_MOVE:
            case AMOTION_EVENT_ACTION_MOVE:
            {
                float x = env->CallFloatMethod(event, id_getX, 0);
                float y = env->CallFloatMethod(event, id_getY, 0);
                io.AddMousePosEvent(x, y);
                break;
            }
            case AMOTION_EVENT_ACTION_SCROLL:
            {
                 float scrollX = env->CallFloatMethod(event, id_getAxisValue, AMOTION_EVENT_AXIS_HSCROLL, 0);
                 float scrollY = env->CallFloatMethod(event, id_getAxisValue, AMOTION_EVENT_AXIS_VSCROLL, 0);
                 io.AddMouseWheelEvent(scrollX, scrollY);
                 break;
            }
            default:
                break;
        }
        
        if (io.WantCaptureMouse)
            return JNI_TRUE; 
    }

    return nativeInjectEvent(env, instance, event, aa);
}

static void ThreadLoadIl2Cpp(std::string nativeLibraryDir)
{
    LOGI("[+] Waiting for il2cpp...");

    auto il2cpppath = nativeLibraryDir + "/libil2cpp.so";

    {
        void* handle;
        while ((handle = dlopen(il2cpppath.c_str(), RTLD_LAZY | RTLD_NODELETE)) == NULL)
            std::this_thread::sleep_for(std::chrono::seconds(1));

        void* addr = dlsym(handle, "JNI_OnLoad");
        if (addr == NULL)
        {
            LOGE("[!] Fail to get symbol address.");
            return;
        }

        Dl_info  info;
        if (!dladdr(addr, &info))
        {
            LOGE("[!] Fail to get symbol info.");
            return;
        }

        libaddress = (uintptr_t)info.dli_fbase;
    }

    std::this_thread::sleep_for(std::chrono::seconds(5));

    il2cpp_find_api(il2cpppath.c_str());

    LOGI("[+] Library loaded: %x", libaddress);

    Il2CppLoad();

    s_WaitingForLoad = 0;
}

jboolean (*load)(JNIEnv *env, jclass clazz, jstring str);
jboolean _load(JNIEnv *env, jclass clazz, jstring str)
{
    jboolean result = load(env, clazz, str);
    if (result)
    {
        const char* nativeLibraryDir = env->GetStringUTFChars(str, NULL);

        std::thread thread(&ThreadLoadIl2Cpp, std::string(nativeLibraryDir));
        thread.detach();

        env->ReleaseStringUTFChars(str, nativeLibraryDir);
    }
    return result;
}

jint (*RegisterNatives)(JNIEnv*, jclass, const JNINativeMethod*, jint);
jint _RegisterNatives(JNIEnv *env, jclass clazz, const JNINativeMethod* methods, jint nMethods)
{
    for (jint i=0;i<nMethods;i++)
    {
        JNINativeMethod *method = (JNINativeMethod*)methods + i;
        if (strcmp(method->name, "load") == 0)
            DobbyHook(method->fnPtr, (void*)_load, (void**)&load);

		if (strcmp(method->name, "nativeInjectEvent") == 0)
            DobbyHook(method->fnPtr, (void*)_nativeInjectEvent, (void**)&nativeInjectEvent);
    }

    return RegisterNatives(env, clazz, methods, nMethods);
}


static void MeccaStyle()
{
    ImGuiStyle& style = ImGui::GetStyle();
    ImVec4* colors = style.Colors;

    style.WindowRounding = 12.0f;
    style.FrameRounding = 6.0f;
    style.WindowBorderSize = 0.0f;
    style.FrameBorderSize = 1.0f;

    colors[ImGuiCol_WindowBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.85f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.50f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.80f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_CheckMark] = ImVec4(1.00f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_SliderGrab] = ImVec4(0.90f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(1.00f, 0.20f, 0.20f, 1.00f);
    colors[ImGuiCol_Button] = ImVec4(0.40f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.60f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.80f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.10f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.20f, 0.00f, 0.00f, 1.00f);
    
    colors[ImGuiCol_Tab] = ImVec4(0.20f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_TabHovered] = ImVec4(0.80f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_TabActive] = ImVec4(1.00f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_TabUnfocused] = ImVec4(0.10f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_TabUnfocusedActive] = ImVec4(0.40f, 0.00f, 0.00f, 1.00f);

    colors[ImGuiCol_ResizeGrip] = ImVec4(1.00f, 0.00f, 0.00f, 0.50f);
    colors[ImGuiCol_ResizeGripHovered] = ImVec4(1.00f, 0.00f, 0.00f, 0.80f);
}

static void SetupImGUI(int width, int height)
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO & io = ImGui::GetIO();
    io.DisplaySize = ImVec2((float)width, (float)height);

    ImGui::StyleColorsDark();

    ImGui_ImplOpenGL3_Init("#version 100");

    if (std::filesystem::exists("/system/fonts/Roboto-Medium.ttf"))
        io.Fonts->AddFontFromFileTTF("/system/fonts/Roboto-Medium.ttf", 32.0f);
    else if (std::filesystem::exists("/system/fonts/Roboto-Regular.ttf"))
        io.Fonts->AddFontFromFileTTF("/system/fonts/Roboto-Regular.ttf", 32.0f);

    MeccaStyle();

    ImGui::GetStyle().ScaleAllSizes(3.0f);
}

ImU32 MedinaColor(float speed, float alpha = 255.0f)
{
    float time = ImGui::GetTime() * speed;
    float r = (sin(time) * 0.5f) + 0.5f;
    float g = (sin(time + 2.094f) * 0.5f) + 0.5f;
    float b = (sin(time + 4.188f) * 0.5f) + 0.5f;
    return IM_COL32((int)(r * 255), (int)(g * 255), (int)(b * 255), (int)alpha);
}

EGLBoolean _EglSwapBuffers(EGLDisplay dpy, EGLSurface surface)
{
    while (s_WaitingForLoad)
        std::this_thread::sleep_for(std::chrono::seconds(2));

    if (!s_InitializeGUI)
    {
        EGLint glWidth, glHeight;
        eglQuerySurface(dpy, surface, EGL_WIDTH, &glWidth);
        eglQuerySurface(dpy, surface, EGL_HEIGHT, &glHeight);

        SetupImGUI(glWidth, glHeight);
        s_InitializeGUI = 1;

        LOGI("[+] Attach 'il2cpp' in MainThread.");

        il2cpp_attach();
    }

    if (bInitializedLoad && s_InitializeGUI)
    {
        ImGuiIO & io = ImGui::GetIO();

        ImGui_ImplOpenGL3_NewFrame();
        {
            std::lock_guard<std::mutex> lock(imgui_input_mutex);
            ImGui::NewFrame();
        }

        OnRenderGUI();

        ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
        OnDrawBackground(draw_list);

        ImU32 Medina = MedinaColor(2.0f);
        char wm_buf[128];

        float dt = ((float(*)(void))(libaddress + 0x3d55718))();

        sprintf(wm_buf, "FPS: %.1f", 1.0f / dt);
        draw_list->AddRectFilled(ImVec2(30, 30), ImVec2(680, 100), IM_COL32(0,0,0,180), 10.0f);
        draw_list->AddRect(ImVec2(30, 30), ImVec2(680, 100), Medina, 10.0f, 0, 4.0f);
        draw_list->AddText(ImVec2(50, 45), IM_COL32(255, 255, 255, 255), wm_buf);

        ImGui::EndFrame();
        ImGui::Render();
        glViewport(0, 0, (int)io.DisplaySize.x, (int)io.DisplaySize.y);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }

    return EglSwapBuffers(dpy, surface);
}

extern "C"
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved)
{
    JNIEnv* env;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK)
        return JNI_ERR;

    DobbyHook((void *)env->functions->RegisterNatives, (void *)_RegisterNatives, (void **)&RegisterNatives);

    return JNI_VERSION_1_6;
}

uintptr_t findLibrary(const char* libname, const char* perm, std::string& path)
{
    FILE* fp = fopen("/proc/self/maps", "r");
    if (fp == NULL)
        return 0x0;

    uintptr_t result = 0x0;

    char buff[1024] = {0};
    while (fgets(buff, sizeof(buff), fp) != NULL)
    {
        if (strstr(buff, libname) == NULL || strstr(buff, perm) == NULL)
            continue;

        result = (uintptr_t)strtoul(buff, NULL, 16);

        buff[strcspn(buff, "\n")] = '\0';

        path = strchr(buff, '/');
        break;
    }

    fclose(fp);
    return result != 0x0 ? result : findLibrary(libname, "rw-p", path);
}

static void ThreadLoad()
{
    LOGI("[+] ThreadLoad initialized.");

    LOGI("[+] Waiting for UI.");
    {
        void* addr;
        while ((addr = dlsym(RTLD_NEXT, "eglSwapBuffers")) == NULL)
            std::this_thread::sleep_for(std::chrono::seconds(1));

        DobbyHook(addr, (void*)_EglSwapBuffers, (void**)&EglSwapBuffers);
    }
}

__attribute__((constructor))
static void Initialize()
{
    LOGI("[+] Initialize library .");

    std::thread thread(ThreadLoad);
    thread.detach();
}

__attribute__((destructor))
static void Destroy()
{
    LOGI("[+] Destruct library.");
}

