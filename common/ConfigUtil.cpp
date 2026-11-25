/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

/*
 * Configuration file utilities and helpers.
 * Functions: getString(), getInt(), getBool() - Config value accessors
 */

#include <config.h>

#include "ConfigUtil.hpp"

#include <common/Util.hpp>

#include <Poco/Util/AbstractConfiguration.h>
#include <Poco/Util/XMLConfiguration.h>

#include <algorithm>
#include <cassert>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>


namespace ConfigUtil
{
// Set by initialize(). On the apps COOLWSD is created and run repeatedly
// in-process, each run owning the config it passes here, so Config is re-pointed
// at the current run's instead of being asserted to be null; the value accessors
// below still fall back to their defaults until the first run initializes it, so
// their "is initialized" asserts let a null Config pass on an app, where a null
// Config really is a bug only on the server.
static const Poco::Util::AbstractConfiguration* Config = nullptr;

#if ENABLE_SSL
RuntimeConstant<bool> SslEnabled;
RuntimeConstant<bool> SslTermination;
#endif

// Add default values of new entries here, so there is a sensible default in case
// the setting is missing from the config file. It is possible that users do not
// update their config files, and we are backward compatible.
// These defaults should be the same
// 1) here
// 2) in the 'default' attribute in coolwsd.xml, which is for documentation
// 3) the default parameter of getConfigValue() call. That is used when the
//    setting is present in coolwsd.xml, but empty (i.e. use the default).
// ConfigUtilTests checks 1) against 2).
// NOTE: Poco doesn't index the first entry in an array, so omit '[0]'.
// NOTE: This is sorted, please keep it sorted as it's friendlier to readers,
//       except for properties, which are sorted before the value, e.g.
//       "setting[@name]" before "setting", which is more readable.
const Util::UnorderedStringMap<std::string> DefAppConfig = {
    { "admin_console.enable", "true" },
    { "admin_console.enable_pam", "false" },
    { "admin_console.logging.admin_action", "true" },
    { "admin_console.logging.admin_login", "true" },
    { "admin_console.logging.metrics_fetch", "true" },
    { "admin_console.logging.monitor_connect", "true" },
    { "admin_console.password", "" },
    { "admin_console.username", "" },
    { "ai.allow_user_settings", "true" },
    { "ai.api_key", "" },
    { "ai.api_url", "" },
    { "ai.deck_budgets.max_slides", "30" },
    { "ai.enabled", "false" },
    { "ai.ethical_rating_message", "true" },
    { "ai.first_use_notice", "true" },
    { "ai.image_api_key", "" },
    { "ai.image_api_url", "" },
    { "ai.image_model", "" },
    { "ai.image_size", "" },
    { "ai.mcp.api_key", "" },
    { "ai.mcp.enable", "false" },
    { "ai.mcp.max_file_size", "104857600" },
    { "ai.mcp.max_running_tools", "8" },
    { "ai.model", "" },
    { "ai.show_ai_notebookbar", "false" },
    { "ai.show_ai_sidebar", "false" },
    { "allowed_languages", "de_DE en_GB en_US es_ES fr_FR it nl pt_BR pt_PT ru" },
    { "allow_update_popup", "true" },
    { "browser_logging", ENABLE_DEBUG ? "true" : "false" },
    { "cache_files.path", "cache" },
    { "cache_files.expiry_min", "3000" },
    { "canvas_slideshow_enabled", "true" },
    { "certificates.database_path", "" },
    { "child_root_path[@relative]", "true" },
    { "child_root_path", "jails" },
    { "client_document_loading.enable", "false" },
    { "comment_avatar", "" },
    { "crash_core_path", "" },
    { "deepl.allow_user_settings", "false" },
    { "deepl.api_url", "" },
    { "deepl.auth_key", "" },
    { "deepl.enabled", "false" },
    { "document_signing.enable", "true" },
    { "duden.allow_user_settings", "false" },
    { "duden.api_key", "" },
    { "duden.base_url", "" },
    { "duden.dictionaries", "" },
    { "duden.enabled", "false" },
    { "duden.message_level", "1" },
    { "duden.orthography_standard", "duden" },
    { "duden.property_sets", "" },
    { "duden.spellchecking_level", "3" },
    { "duden.ssl_verification", "true" },
    { "enable_websocket_urp", "false" },
    { "experimental_features", ENABLE_EXPERIMENTAL_DEFAULT },
    { "extra_export_formats.impress_bmp", "false" },
    { "extra_export_formats.impress_gif", "false" },
    { "extra_export_formats.impress_png", "false" },
    { "extra_export_formats.impress_svg", "false" },
    { "extra_export_formats.impress_tiff", "false" },
#if ENABLE_FEATURE_LOCK
    { "feature_lock.calc_unlock_highlights", CALC_UNLOCK_HIGHLIGHTS },
    { "feature_lock.draw_unlock_highlights", DRAW_UNLOCK_HIGHLIGHTS },
    { "feature_lock.impress_unlock_highlights", IMPRESS_UNLOCK_HIGHLIGHTS },
    { "feature_lock.is_lock_readonly", "false" },
    { "feature_lock.locked_commands", LOCKED_COMMANDS },
    { "feature_lock.locked_hosts.fallback[@disabled_commands]", "false" },
    { "feature_lock.locked_hosts.fallback[@read_only]", "false" },
    { "feature_lock.locked_hosts.host", "localhost" },
    { "feature_lock.locked_hosts.host[@disabled_commands]", "false" },
    { "feature_lock.locked_hosts.host[@read_only]", "false" },
    { "feature_lock.locked_hosts[@allow]", "false" },
    { "feature_lock.unlock_description", UNLOCK_DESCRIPTION },
    { "feature_lock.unlock_image", "" },
    { "feature_lock.unlock_link", UNLOCK_LINK },
    { "feature_lock.unlock_title", UNLOCK_TITLE },
    { "feature_lock.writer_unlock_highlights", WRITER_UNLOCK_HIGHLIGHTS },
#endif
    { "fetch_update_check", "10" },
    { "fonts_missing.handling", "log" },
    { "file_server_root_path[@relative]", "true" },
    { "file_server_root_path", "browser/../" },
    { "grammalecte.allow_user_settings", "false" },
    { "grammalecte.base_url", "" },
    { "grammalecte.enabled", "false" },
    { "grammalecte.ssl_verification", "true" },
    { "hexify_embedded_urls", "false" },
    { "hide_legacy_script_warning", "false" },
    { "home_mode.enable", "false" },
    { "indirection_endpoint.controller_monitor_url", "" },
    { "indirection_endpoint.migration_timeout_secs", "180" },
    { "indirection_endpoint.server_name", "" },
    { "indirection_endpoint.url", "" },
    { "libretranslate.allow_user_settings", "false" },
    { "libretranslate.api_key", "" },
    { "libretranslate.base_url", "" },
    { "libretranslate.enabled", "false" },
    { "libretranslate.ssl_verification", "true" },
    { "languagetool.allow_user_settings", "false" },
    { "languagetool.api_key", "" },
    { "languagetool.base_url", "" },
    { "languagetool.enabled", "false" },
    { "languagetool.rest_protocol", "" },
    { "languagetool.ssl_verification", "true" },
    { "languagetool.user_name", "" },
    { "memproportion", "80.0" },
    { "mount_jail_tree", "true" },
    { "net.client_pong_timeout_secs", "60" },
    { "net.session_park_timeout_secs", "5" },
    { "net.connection_timeout_secs", "30" },
    { "net.content_security_policy", "" },
    { "net.frame_ancestors", "" },
    { "net.listen", "any" },
    // The net.lok_allow and net.post_allow host lists come from coolwsd.xml alone.
    { "net.proto", "all" },
    { "net.proxy_prefix", "false" },
    { "net.service_root", "" },
    { "num_prespawn_children", NUM_PRESPAWN_CHILDREN },
    { "overwrite_mode.enable", "false" },
    { "per_document.always_save_on_exit", "false" },
    { "per_document.autosave_duration_secs", "300" },
    { "per_document.background_autosave", "true" },
    { "per_document.background_downloadas", "true" },
    { "per_document.background_manualsave", "true" },
    { "per_document.batch_priority", "5" },
    { "per_document.bgsave_priority", "5" },
    { "per_document.bgsave_timeout_secs", "120" },
    { "per_document.cleanup.bad_behavior_period_secs", "60" },
    { "per_document.cleanup.cleanup_interval_ms", "10000" },
    { "per_document.cleanup.idle_time_secs", "300" },
    { "per_document.cleanup.limit_cpu_per", "85" },
    { "per_document.cleanup.limit_dirty_mem_mb", "3072" },
    { "per_document.cleanup.lost_kit_grace_period_secs", "120" },
    { "per_document.cleanup[@enable]", "true" },
    { "per_document.ctl_numerals", "arabic" },
    { "per_document.idle_timeout_secs", "3600" },
    { "per_document.idlesave_duration_secs", "30" },
    { "per_document.limit_convert_secs", "100" },
    { "per_document.limit_file_size_mb", "0" },
    { "per_document.limit_load_secs", "100" },
    { "per_document.limit_num_open_files", "0" },
    { "per_document.limit_stack_mem_kb", "8000" },
    { "per_document.limit_store_failures", "5" },
    { "per_document.limit_virt_mem_mb", "0" },
    { "per_document.max_concurrency", "4" },
    { "per_document.max_concurrent_conversions", "0" },
    { "per_document.min_time_between_saves_ms", "500" },
    { "per_document.min_time_between_uploads_ms", "5000" },
    { "per_document.redlining_as_comments", "false" },
    { "per_view.custom_os_info", "" },
    { "per_view.idle_timeout_secs", "900" },
    { "per_view.min_saved_message_timeout_secs", "6" },
    { "per_view.out_of_focus_timeout_secs", "300" },
    { "preview_cache.limit_dir_size_mb", "1024" },
    { "preview_cache.expiry_min", "1440" },
    { "preview_cache[@enable]", "true" },
    { "product_name", APP_NAME },
    { "quarantine_files.expiry_min", "3000" },
    { "quarantine_files.limit_dir_size_mb", "250" },
    { "quarantine_files.max_versions_to_maintain", "5" },
    { "quarantine_files.path", "" },
    { "quarantine_files[@enable]", "false" },
    { "translation.provider", "" },
    { "view_mode.allow_switching", "true" },
    { "view_mode.file_extensions", "" },
    { "remote_asset_config.url", "" },
    { "remote_config.remote_url", "" },
    { "remote_font_config.url", "" },
    // { "remote_links.enable" - deliberately not set; it follows experimental_features
    { "remote_links.max_chain_depth", "3" },
    { "remote_links.max_links_per_document", "0" },
    { "remote_links.max_remote_docs", "0" },
    { "remote_links.preview_timeout_secs", "60" },
    { "remote_links.reconnect_attempts", "5" },
    { "remote_links.server_url", "" },
#if ENABLE_FEATURE_RESTRICTION
    { "restricted_commands", "" },
#endif
    { "security.allow_external_scripting", "false" },
    { "security.capabilities", "true" },
    { "security.enable_macros_execution", "false" },
    { "security.enable_metrics_unauthenticated", "false" },
    { "security.enable_websocket_urp", "false" },
    { "security.jwt_expiry_secs", "1800" },
    { "security.macro_security_level", "1" },
    // Remote Python compute for Calc =PY() (kit asks; coolwsd POSTs dumb JSON). Default deny.
    { "security.python_compute.enable", "false" },
    { "security.python_compute.url", "http://localhost:8000/v1/execute" },
    { "security.python_compute.api_key", "" },
    { "security.python_compute.timeout_secs", "60" },
    { "security.python_compute.max_payload_bytes", "16777216" },
    { "security.seccomp", "true" },
    { "security.server_signature", ENABLE_DEBUG ? "true" : "false" },
    { "server_name", "" },
    { "serverside_config.idle_timeout_secs", "3600" },
    { "serverside_config.max_idle_subforkits", "5" },
    { "ssl.ca_file_path", COOLWSD_CONFIGDIR "/ca-chain.cert.pem" },
    { "ssl.cert_file_path", COOLWSD_CONFIGDIR "/cert.pem" },
    { "ssl.cipher_list", "" }, // the actual default is macro DEFAULT_CIPHER_SET
    { "ssl.enable", ENABLE_SSL ? "true" : "false" },
    { "ssl.hpkp.max_age", "1000" },
    { "ssl.hpkp.max_age[@enable]", "true" },
    { "ssl.hpkp.pins.pin", "" },
    { "ssl.hpkp.report_uri", "" },
    { "ssl.hpkp.report_uri[@enable]", "false" },
    { "ssl.hpkp[@enable]", "false" },
    { "ssl.hpkp[@report_only]", "false" },
    { "ssl.key_file_path", COOLWSD_CONFIGDIR "/key.pem" },
    { "ssl.min_protocol_version", "TLSv1.2" },
    { "ssl.sts.enabled", "false" },
    { "ssl.sts.max_age", "31536000" },
    { "ssl.termination", "false" },
    { "stop_on_config_change", "false" },
    { "storage.filesystem[@allow]", "false" },
    { "storage.ssl.as_scheme", "true" },
    { "storage.ssl.ca_file_path", "" },
    { "storage.ssl.cert_file_path", "" },
    { "storage.ssl.cipher_list", "" }, // this one defaults to value of ssl.cipher_list[@default]
    // { "storage.ssl.enable" - deliberately not set; for back-compat
    { "storage.ssl.key_file_path", "" },
    { "storage.wopi.access_token.default_lifetime_mins", "0" },
    { "storage.wopi.access_token.refresh_timeout_secs", "60" },
    { "storage.wopi.alias_groups[@mode]", "first" },
    { "storage.wopi.file_plugin.path", "" },
    { "storage.wopi.file_plugin.timeout_secs", "60" },
    { "storage.wopi.file_plugin.signin_timeout_secs", "600" },
    { "storage.wopi.internal_zone", "false" },
    { "storage.wopi.is_legacy_server", "false" },
    { "storage.wopi.locking.refresh", "900" },
    { "storage.wopi.max_file_size", "0" },
    { "storage.wopi[@allow]", "true" },
    { "sys_template_path[@relative]", "true" },
    { "sys_template_path", "systemplate" },
    { "trace.filter.message", "" },
    { "trace.outgoing.record", "false" },
    { "trace.path", "" },
    { "trace.path[@compress]", "true" },
    { "trace.path[@snapshot]", "false" },
    { "trace[@enable]", "false" },
    { "user_interface.default_zoom", "100" },
    { "user_interface.mode", "default" },
    { "user_interface.smart_zoom", "true" },
    { "user_interface.statusbar_save_indicator", "true" },
    { "user_interface.use_integration_theme", "true" },
    { "user_interface.brandProductName", "" },
    { "user_interface.brandProductURL", "" },
    { "user_interface.logoURL", "" },
    { "ver_suffix", "" },
    { "wasm.enable", "false" },
    { "watermark.opacity", "0.2" },
    { "watermark.text", "" },
    { "welcome.enable", "false" },
    { "welcome.onboarding.enable", "true" },
    { "zotero.enable", "true" },
};

// The defaults the server adds to the set above.
const Util::UnorderedStringMap<std::string> DefServerConfig = {
    { "accessibility_statement_url", ACCESSIBILITY_STATEMENT_URL },
    { "help_url", HELP_URL },
    // { "logging.anonymize.anonymize_user_data", "false" }, // Do not set to fallback on filename/username.
    { "logging.anonymize.anonymization_salt", "82589933" },
    { "logging.anonymize.high_strength", "false" },
    { "logging.color", "true" },
    { "logging.disable_server_audit", "false" },
    { "logging.disabled_areas", "Socket,WebSocket,Admin,Pixel" },
    { "logging.docstats", "false" },
    { "logging.file.property[@name]", "path" },
    { "logging.file.property", COOLWSD_LOGFILE },
    { "logging.file.property[1][@name]", "rotation" },
    { "logging.file.property[1]", "never" },
    { "logging.file.property[2][@name]", "archive" },
    { "logging.file.property[2]", "timestamp" },
    { "logging.file.property[3][@name]", "compress" },
    { "logging.file.property[3]", "true" },
    { "logging.file.property[4][@name]", "purgeAge" },
    { "logging.file.property[4]", "10 days" },
    { "logging.file.property[5][@name]", "purgeCount" },
    { "logging.file.property[5]", "10" },
    { "logging.file.property[6][@name]", "rotateOnOpen" },
    { "logging.file.property[6]", "true" },
    { "logging.file.property[7][@name]", "flush" },
    { "logging.file.property[7]", "false" },
    { "logging.file[@enable]", ENABLE_DEBUG ? "true" : "false" },
    { "logging.least_verbose_level_settable_from_client", "fatal" },
    { "logging.level", COOLWSD_LOGLEVEL },
    { "logging.level_startup", "trace" },
    { "logging.lokit_sal_log", "-INFO-WARN" },
    { "logging.most_verbose_level_settable_from_client", "notice" },
    { "logging.protocol", "false" },
    { "logging.userstats", "false" },
    { "logging_ui_cmd.file.property[@name]", "path" },
    { "logging_ui_cmd.file.property", COOLWSD_LOGFILE_UICMD },
    { "logging_ui_cmd.file.property[1][@name]", "purgeCount" },
    { "logging_ui_cmd.file.property[1]", "10" },
    { "logging_ui_cmd.file.property[2][@name]", "rotateOnOpen" },
    { "logging_ui_cmd.file.property[2]", "true" },
    { "logging_ui_cmd.file.property[3][@name]", "flush" },
    { "logging_ui_cmd.file.property[3]", "false" },
    { "logging_ui_cmd.file[@enable]", ENABLE_DEBUG ? "true" : "false" },
    { "logging_ui_cmd.merge", "true" },
    { "logging_ui_cmd.merge_display_end_time", "false" },
    { "ssl.ssl_verification", SSL_VERIFY },
    { "trace_event.path", COOLWSD_TRACEEVENTFILE },
    { "trace_event[@enable]", "false" },
};

static Util::UnorderedStringMap<std::string> buildDefaultAppConfig()
{
    Util::UnorderedStringMap<std::string> config = DefAppConfig;
    config.emplace("accessibility.enable", Util::isMobileApp() ? "true" : "false");
    if (!Util::isMobileApp())
        config.insert(DefServerConfig.begin(), DefServerConfig.end());
    else
    {
        // The embedded app talks to its own kit over a loopback connection that carries no
        // certificate, so it serves plain HTTP.
        config.insert_or_assign("ssl.enable", "false");
        config.insert_or_assign("ssl.termination", "false");
    }
    return config;
}

void initialize(const Poco::Util::AbstractConfiguration* config)
{
    assert(config && "Cannot initialize with invalid config instance");
    // The apps run a fresh COOLWSD in a loop, each with its own configuration that dies with it.
    // Adopt the current run's rather than leaving Config dangling at the previous run's.
    assert((Util::isMobileApp() || !Config) && "Config is already initialized.");
    Config = config;

#if ENABLE_SSL
    SslEnabled.set(getBool("ssl.enable", true));
    SslTermination.set(getBool("ssl.termination", false));
#endif
}

void initialize(const std::string& xml)
{
    static Poco::AutoPtr<Poco::Util::XMLConfiguration> XmlConfig;
    assert(!XmlConfig && "Config is already initialized.");

    std::istringstream iss(xml);
    XmlConfig.reset(new Poco::Util::XMLConfiguration(iss));
    initialize(XmlConfig);
}

const Poco::Util::AbstractConfiguration* setConfigForTest(const Poco::Util::AbstractConfiguration* config)
{
    const Poco::Util::AbstractConfiguration* previous = Config;
    Config = config;
    return previous;
}

void initializeFromFile(const std::string& filename)
{
    std::ifstream ifs(filename);
    if (!ifs)
    {
        throw std::invalid_argument("The config xml file [" + filename +
                                    "] is invalid or not found");
    }

    std::ostringstream oss;
    oss << ifs.rdbuf();
    initialize(oss.str());
}

bool isInitialized() { return Config != nullptr; }

const Util::UnorderedStringMap<std::string>& getDefaultAppConfig()
{
    static const Util::UnorderedStringMap<std::string> config = buildDefaultAppConfig();
    return config;
}

/// Recursively extract the sub-keys of the given parent key.
static void extract(const std::string& parentKey, const Poco::Util::AbstractConfiguration& config,
             std::map<std::string, std::string>& map)
{
    if (parentKey.empty() || !config.has(parentKey))
    {
        // For some unclear reason, we sometimes get
        // an empty key. This results in all entries
        // have a leading '.', which is unexpected.
        return;
    }

    std::vector<std::string> keys;
    config.keys(parentKey, keys);
    const std::string parentKeyDot = parentKey + '.';
    for (const std::string& subKey : keys)
    {
        const auto key = parentKeyDot + subKey;
        if (config.has(key))
        {
            map.emplace(key, getConfigValue(config, key, std::string()));
            extract(key, config, map);
        }
    }
}

std::map<std::string, std::string> extractAll(const Poco::Util::AbstractConfiguration& config)
{
    std::map<std::string, std::string> map;

    std::vector<std::string> keys;
    config.keys(keys);
    for (const std::string& key : keys)
    {
        // extract() only records a key's children, so a top-level leaf with
        // no children of its own (e.g. server_name) would never be recorded
        // by the loop below.
        std::vector<std::string> childKeys;
        config.keys(key, childKeys);
        if (childKeys.empty() && config.has(key))
            map.emplace(key, getConfigValue(config, key, std::string()));

        extract(key, config, map);
    }

    // These keys have no values, but Poco gives us the values of
    // their children concatenated, which is worse than useless.
    // E.g. logging.file: /tmp/coolwsd.lognevertimestamptrue10 days10truefalse
    map.erase("admin_console.logging");
    map.erase("feature_lock.locked_hosts");
    map.erase("logging.anonymize");
    map.erase("logging.file");
    map.erase("logging_ui_cmd.file");
    map.erase("net.lok_allow");
    map.erase("net.post_allow");
    map.erase("per_document.cleanup");
    map.erase("ssl.hpkp");
    map.erase("ssl.hpkp.pins");
    map.erase("ssl.sts");
    map.erase("storage.filesystem");
    map.erase("storage.ssl");
    map.erase("storage.wopi");
    map.erase("storage.wopi.alias_groups");
    map.erase("storage.wopi.file_plugin");
    map.erase("storage.wopi.locking");
    map.erase("trace.filter");
    map.erase("trace.outgoing");

    return map;
}

bool isWsdOnlyKey(std::string_view key)
{
    static constexpr std::string_view wsdOnlyKeys[] = {
        "admin_console.password",
        "admin_console.secure_password",
        "admin_console.username",
        "ai.api_key",
        "ai.image_api_key",
        "ai.mcp.api_key",
        "deepl.auth_key",
        "duden.api_key",
        "languagetool.api_key",
        "libretranslate.api_key",
        "logging.anonymize.anonymization_salt",
        "support_key",
    };
    return std::find(std::begin(wsdOnlyKeys), std::end(wsdOnlyKeys), key) != std::end(wsdOnlyKeys);
}

std::string getLoggableConfig(const Poco::Util::AbstractConfiguration& config)
{
    const std::map<std::string, std::string> allConfigs = extractAll(config);
    std::ostringstream ossConfig;
    for (const auto& pair : allConfigs)
    {
        const auto& defAppConfig = getDefaultAppConfig();
        const auto it = defAppConfig.find(pair.first);
        if (it == defAppConfig.end() || it->second != pair.second)
        {
            if (isWsdOnlyKey(pair.first))
            {
                // Redact sensitive entries.
                ossConfig << '\t' << pair.first << ": <redacted>\n";
            }
            else
            {
                ossConfig << '\t' << pair.first << ": " << pair.second << '\n';
            }
        }
    }

    return ossConfig.str();
}

std::string getString(const std::string& key, const std::string& def)
{
    assert((Util::isMobileApp() || Config) && "Config is not initialized.");
    return (Config != nullptr) ? Config->getString(key, def) : def;
}

bool getBool(const std::string& key, const bool def)
{
    if constexpr (Util::isFuzzing())
    {
        return def;
    }

    assert((Util::isMobileApp() || Config) && "Config is not initialized.");
    return (Config != nullptr) ? Config->getBool(key, def) : def;
}

int getInt(const std::string& key, const int def)
{
    assert((Util::isMobileApp() || Config) && "Config is not initialized.");
    return (Config != nullptr) ? Config->getInt(key, def) : def;
}

std::vector<std::string> getIndexedKeys(const Poco::Util::AbstractConfiguration& config,
                                        const std::string& root, const std::string& element)
{
    Poco::Util::AbstractConfiguration::Keys keys;
    config.keys(root, keys);

    std::vector<std::pair<std::size_t, std::string>> indexed;
    for (const std::string& key : keys)
    {
        std::size_t index = 0;
        if (key != element)
        {
            // element[N]
            if (key.size() <= element.size() + 2 || key.compare(0, element.size(), element) != 0 ||
                key[element.size()] != '[' || key.back() != ']')
                continue;

            const std::string number = key.substr(element.size() + 1, key.size() - element.size() - 2);
            if (number.empty() ||
                number.find_first_not_of("0123456789") != std::string::npos)
                continue;

            index = std::stoul(number);
        }

        indexed.emplace_back(index, root + '.' + key);
    }

    std::sort(indexed.begin(), indexed.end());

    std::vector<std::string> paths;
    paths.reserve(indexed.size());
    for (std::pair<std::size_t, std::string>& entry : indexed)
        paths.push_back(std::move(entry.second));

    return paths;
}

std::vector<std::string> getIndexedKeys(const std::string& root, const std::string& element)
{
    if (Config == nullptr)
        return std::vector<std::string>();

    return getIndexedKeys(*Config, root, element);
}

bool has(const std::string& key)
{
    assert((Util::isMobileApp() || Config) && "Config is not initialized.");
    return (Config != nullptr) ? Config->has(key) : false;
}

bool hasProperty(const std::string& key)
{
    assert((Util::isMobileApp() || Config) && "Config is not initialized.");
    return (Config != nullptr) ? Config->hasProperty(key) : false;
}

} // namespace ConfigUtil

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
