// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A sound card for tests, without hardware: a device this process gives to
// PipeWire, with one profile and, on its profile devices 0 and 1, a speaker
// route and a headphones route, as a laptop's UCM card has. Plugging is
// setHeadphones(). Its sinks are the test's (null sinks with device.id and
// card.profile.device).

#pragma once

#include <pipewire/pipewire.h>
#include <spa/monitor/device.h>
#include <spa/monitor/utils.h>
#include <spa/param/profile.h>
#include <spa/param/route.h>
#include <spa/pod/builder.h>

#include <array>

class StandInCard
{
public:
    enum class Routes {
        None, ///< The card has no routes at all.
        Listed, ///< EnumRoute only: none is active.
        Active, ///< And Route: each profile device's active one.
    };

    StandInCard(const char *name, Routes routes, spa_param_availability headphones = SPA_PARAM_AVAILABILITY_no)
        : m_routes(routes)
        , m_headphones(headphones)
    {
        pw_init(nullptr, nullptr);
        spa_hook_list_init(&m_hooks);
        m_device.iface = SPA_INTERFACE_INIT(SPA_TYPE_INTERFACE_Device, SPA_VERSION_DEVICE, &s_methods, this);
        m_params = {SPA_PARAM_INFO(SPA_PARAM_EnumProfile, SPA_PARAM_INFO_READ), SPA_PARAM_INFO(SPA_PARAM_Profile, SPA_PARAM_INFO_READWRITE),
                    SPA_PARAM_INFO(SPA_PARAM_EnumRoute, SPA_PARAM_INFO_READ), SPA_PARAM_INFO(SPA_PARAM_Route, SPA_PARAM_INFO_READWRITE)};
        m_loop = pw_thread_loop_new("stand-in-card", nullptr);
        m_context = pw_context_new(pw_thread_loop_get_loop(m_loop), nullptr, 0);
        pw_thread_loop_start(m_loop);
        pw_thread_loop_lock(m_loop);
        m_core = pw_context_connect(m_context, nullptr, 0);
        if (m_core) {
            const spa_dict_item items[] = {SPA_DICT_ITEM_INIT(PW_KEY_MEDIA_CLASS, "Audio/Device"), SPA_DICT_ITEM_INIT(PW_KEY_DEVICE_NAME, name),
                                           SPA_DICT_ITEM_INIT(PW_KEY_DEVICE_DESCRIPTION, name)};
            const spa_dict props = SPA_DICT_INIT_ARRAY(items);
            m_proxy = pw_core_export(m_core, SPA_TYPE_INTERFACE_Device, &props, &m_device, 0);
        }
        pw_thread_loop_unlock(m_loop);
    }
    ~StandInCard()
    {
        pw_thread_loop_lock(m_loop);
        if (m_proxy) {
            pw_proxy_destroy(m_proxy);
        }
        if (m_core) {
            pw_core_disconnect(m_core);
        }
        pw_thread_loop_unlock(m_loop);
        pw_thread_loop_stop(m_loop);
        pw_context_destroy(m_context);
        pw_thread_loop_destroy(m_loop);
    }
    StandInCard(const StandInCard &) = delete;
    StandInCard &operator=(const StandInCard &) = delete;

    /// Its global id, for device.id; SPA_ID_INVALID until PipeWire gave one.
    uint32_t id()
    {
        pw_thread_loop_lock(m_loop);
        const uint32_t id = m_proxy ? pw_proxy_get_bound_id(m_proxy) : SPA_ID_INVALID;
        pw_thread_loop_unlock(m_loop);
        return id;
    }

    void setHeadphones(spa_param_availability available)
    {
        pw_thread_loop_lock(m_loop);
        m_headphones = available;
        for (spa_param_info &p : m_params) {
            if (p.id == SPA_PARAM_EnumRoute || p.id == SPA_PARAM_Route) {
                p.flags ^= SPA_PARAM_INFO_SERIAL;
            }
        }
        emitInfo();
        pw_thread_loop_unlock(m_loop);
    }

private:
    void emitInfo()
    {
        spa_device_info info = SPA_DEVICE_INFO_INIT();
        info.change_mask = SPA_DEVICE_CHANGE_MASK_PARAMS;
        info.params = m_params.data();
        info.n_params = m_routes == Routes::None ? 2 : m_routes == Routes::Listed ? 3 : 4;
        spa_device_emit_info(&m_hooks, &info);
    }
    static int addListener(void *object, spa_hook *listener, const spa_device_events *events, void *data)
    {
        auto *self = static_cast<StandInCard *>(object);
        spa_hook_list save;
        spa_hook_list_isolate(&self->m_hooks, &save, listener, events, data);
        self->emitInfo();
        spa_hook_list_join(&self->m_hooks, &save);
        return 0;
    }
    static int sync(void *object, int seq)
    {
        spa_device_emit_result(&static_cast<StandInCard *>(object)->m_hooks, seq, 0, 0, nullptr);
        return 0;
    }
    spa_pod *param(spa_pod_builder *b, uint32_t id, uint32_t index) const
    {
        spa_pod_frame f;
        if (id == SPA_PARAM_EnumProfile || id == SPA_PARAM_Profile) {
            if (index > 0) {
                return nullptr;
            }
            return static_cast<spa_pod *>(spa_pod_builder_add_object(b, SPA_TYPE_OBJECT_ParamProfile, id, SPA_PARAM_PROFILE_index, SPA_POD_Int(0),
                                                                     SPA_PARAM_PROFILE_name, SPA_POD_String("HiFi"), SPA_PARAM_PROFILE_priority,
                                                                     SPA_POD_Int(100), SPA_PARAM_PROFILE_available,
                                                                     SPA_POD_Id(SPA_PARAM_AVAILABILITY_yes)));
        }
        if (index > 1) {
            return nullptr;
        }
        const int32_t device = int32_t(index);
        const int32_t profile = 0;
        spa_pod_builder_push_object(b, &f, SPA_TYPE_OBJECT_ParamRoute, id);
        spa_pod_builder_add(b, SPA_PARAM_ROUTE_index, SPA_POD_Int(device), SPA_PARAM_ROUTE_direction, SPA_POD_Id(SPA_DIRECTION_OUTPUT),
                            SPA_PARAM_ROUTE_name, SPA_POD_String(index == 0 ? "[Out] Speaker" : "[Out] Headphones"), SPA_PARAM_ROUTE_priority,
                            SPA_POD_Int(index == 0 ? 100 : 200), SPA_PARAM_ROUTE_available,
                            SPA_POD_Id(index == 0 ? SPA_PARAM_AVAILABILITY_unknown : m_headphones), SPA_PARAM_ROUTE_profiles,
                            SPA_POD_Array(sizeof(int32_t), SPA_TYPE_Int, 1, &profile), SPA_PARAM_ROUTE_devices,
                            SPA_POD_Array(sizeof(int32_t), SPA_TYPE_Int, 1, &device), 0);
        if (id == SPA_PARAM_Route) {
            spa_pod_builder_add(b, SPA_PARAM_ROUTE_device, SPA_POD_Int(device), SPA_PARAM_ROUTE_profile, SPA_POD_Int(profile), 0);
        }
        return static_cast<spa_pod *>(spa_pod_builder_pop(b, &f));
    }
    static int enumParams(void *object, int seq, uint32_t id, uint32_t start, uint32_t max, const spa_pod *)
    {
        auto *self = static_cast<StandInCard *>(object);
        for (uint32_t i = start; i - start < max; ++i) {
            uint8_t buffer[1024];
            spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
            spa_result_device_params result{};
            result.id = id;
            result.index = i;
            result.next = i + 1;
            result.param = self->param(&b, id, i);
            if (!result.param) {
                break;
            }
            spa_device_emit_result(&self->m_hooks, seq, 0, SPA_RESULT_TYPE_DEVICE_PARAMS, &result);
        }
        return 0;
    }
    static int setParam(void *, uint32_t, uint32_t, const spa_pod *)
    {
        return 0; // one profile, one route each: WirePlumber's choice is the one there is
    }

    static constexpr spa_device_methods s_methods{SPA_VERSION_DEVICE_METHODS, addListener, sync, enumParams, setParam};

    Routes m_routes;
    spa_param_availability m_headphones; // under the loop's lock
    spa_device m_device{};
    spa_hook_list m_hooks{};
    std::array<spa_param_info, 4> m_params{};
    pw_thread_loop *m_loop = nullptr;
    pw_context *m_context = nullptr;
    pw_core *m_core = nullptr;
    pw_proxy *m_proxy = nullptr;
};
