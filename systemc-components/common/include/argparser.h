/*
 * Copyright (c) 2023 Qualcomm Innovation Center, Inc. All Rights Reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef __GS_ARG_PARSER_H__
#define __GS_ARG_PARSER_H__

#include <scp/report.h>
#include <cci_configuration>
#include <iostream>
#include <string>
#include <vector>
#include <sstream>
#include <scp/report.h>
#include <getopt.h>
#include <memory>
#include "luafile_tool.h"

/**
 * This is an example VP command line arguments parser to call the proper APIs of the
 * LuaFile_Tool class to configure a platform and populate CCI parameters.
 */

class ArgParser
{
    SCP_LOGGER();

public:
    ArgParser(cci::cci_broker_handle a_broker, const int argc, char* const argv[], bool enforce_config_file = false)
        : lua()
    {
        SCP_DEBUG(()) << "ArgParser Constructor";
        parseCommandLineWithGetOpt(a_broker, argc, argv, enforce_config_file);
    }

protected:
    /// convert "foo=bar" kind of command line arg to std::pair<std::string, std::string>
    /**
     *
     * @param arg The "foo=bar" cmd line argument.
     * @return std::pair<std::string, std::string> key-value pair of the cmd line argument.
     */
    static bool is_valid_json_value(const std::string& v)
    {
        const auto prev = sc_core::sc_report_handler::set_actions("/Accellera/CCI/CCI_VALUE_FAILURE",
                                                                  sc_core::SC_THROW);
        bool ok = false;
        try {
            cci::cci_value parsed = cci::cci_value::from_json(v);
            ok = !parsed.is_null() || v == "null";
        } catch (...) {
            ok = false;
        }
        sc_core::sc_report_handler::set_actions("/Accellera/CCI/CCI_VALUE_FAILURE", prev);
        return ok;
    }

    static std::string quote_json_string(const std::string& raw)
    {
        std::string out = "\"";
        for (unsigned char c : raw) {
            if (c == '"' || c == '\\') {
                out.push_back('\\');
            }
            out.push_back(static_cast<char>(c));
        }
        out.push_back('"');
        return out;
    }

    std::pair<std::string, std::string> get_key_val_args(const std::string& arg)
    {
        const auto eq = arg.find('=');
        if (eq == std::string::npos || eq == 0) {
            SCP_FATAL(()) << "parameter name not found!" << std::endl;
        }
        std::string key = arg.substr(0, eq);
        std::string value = arg.substr(eq + 1);

        if (value.empty()) {
            value = "\"\"";
        } else if (!is_valid_json_value(value)) {
            value = quote_json_string(value);
        }

        SCP_INFO(()) << "Setting param " << key << " to value " << value;

        return std::make_pair(key, value);
    }

    /// Parses the command line with getopt and extracts the luafile option.
    /**
     *
     * @param argc The argc of main(...).
     * @param argv The argv of main(...).
     */
    void parseCommandLineWithGetOpt(cci::cci_broker_handle a_broker, const int argc, const char* const* argv,
                                    bool enforce_config_file)
    {
        SCP_INFO(()) << "Parse command line for --gs_luafile option (" << argc << " arguments)";

        bool luafile_found = false;
        char* images_dir = NULL;
        // getopt permutes argv array, so copy it to argv_cp (NULL-terminated per POSIX)
        const int safe_argc = argc > 0 ? argc : 0;
        std::vector<std::unique_ptr<char[]>> argv_cp;
        std::vector<char*> argv_cp_raw(static_cast<size_t>(safe_argc) + 1, nullptr);
        for (int i = 0; i < safe_argc; i++) {
            size_t len = strlen(argv[i]) + 1; // count \0
            argv_cp.emplace_back(std::make_unique<char[]>(len));
            strcpy(argv_cp[i].get(), argv[i]);
            argv_cp_raw[static_cast<size_t>(i)] = argv_cp[static_cast<size_t>(i)].get();
        }

        // configure getopt
        optind = 0; // reset of getopt
        opterr = 0; // avoid error message for not recognized option

        // Don't add 'i' here. It must be specified as a long option.
        const char* optstring = "l:p:";

        struct option long_options[] = { { "gs_luafile", required_argument, 0, 'l' }, // '--luafile filename'
                                         { "param", required_argument, 0, 'p' },      // --param foo.baa=10
                                         { "images-dir", required_argument, 0, 'i' }, // --images-dir path
                                         { 0, 0, 0, 0 } };

        // parse --images-dir first to make it available to every lua config
        while (safe_argc > 0) {
            int c = getopt_long(safe_argc, argv_cp_raw.data(), optstring, long_options, 0);
            if (c == EOF) break;
            if (c == 'i') images_dir = optarg;
        }
        optind = 0; // reset of getopt

        while (safe_argc > 0) {
            int c = getopt_long(safe_argc, argv_cp_raw.data(), optstring, long_options, 0);
            if (c == EOF) break;

            switch (c) {
            case 'l': // -l and --gs_luafile
            {
                SCP_INFO(()) << "Option --gs_luafile with value " << optarg;
                SCP_INFO(()) << "Lua file command line parser: parse option --gs_luafile " << optarg << std::endl;
                lua.config(a_broker, optarg, images_dir);
                luafile_found = true;
                break;
            }

            case 'p': // -p and --param
            {
                auto param = get_key_val_args(std::string(optarg));
                a_broker.set_preset_cci_value(param.first, cci::cci_value(cci::cci_value::from_json(param.second)));
                break;
            }

            default:
                /* unrecognized option */
                break;
            }
        }

        if (enforce_config_file && !luafile_found) {
            SCP_FATAL(()) << "fatal: missing required --gs_luafile argument";
        }
    }

private:
    gs::LuaFile_Tool lua;
};

#endif