-- include subprojects
includes("lib/commonlibsse-ng")

-- set project constants
set_project("NoHairClipBack")
set_version("1.0.0")
set_license("GPL-3.0")
set_languages("c++23")
set_warnings("allextra")

-- add common rules
add_rules("mode.debug", "mode.release", "mode.releasedbg")
add_rules("plugin.vsxmake.autoupdate")

-- define targets
target("NoHairClipBack")
    add_rules("commonlibsse-ng.plugin", {
        name = "No Hair Clipping Backpacks (FSMP)",
        author = "hasaryo",
        description = "Universal FSMP hair-to-backpack collision plugin for Skyrim SE 1.5.97, AE 1.6.1170, and AE 1.7.104"
    })

    -- add src files
    add_files("src/**.cpp")
    add_headerfiles("src/**.h")
    add_includedirs("src")
    set_pcxxheader("src/pch.h")

    after_build(function(target)
        local mod_root = [[F:\Facti\mods\NoHairClipBack_Dev]]
        local deploy_dir = path.join(mod_root, "SKSE", "Plugins")
        if not os.isdir(mod_root) then
            print("Note: Deploy directory not present, skipping local dev copy: " .. mod_root)
            return
        end
        os.mkdir(deploy_dir)

        local dll = target:targetfile()
        local pdb = target:symbolfile()
        local ini = path.join(os.projectdir(), "config", "NoHairClipBack.ini")

        if not os.isfile(dll) then
            raise("Built DLL not found: %s", dll)
        end
        if not os.isfile(ini) then
            raise("Config INI not found: %s", ini)
        end

        os.cp(dll, deploy_dir)
        print("Copied DLL -> " .. path.join(deploy_dir, path.filename(dll)))
        if os.isfile(pdb) then
            os.cp(pdb, deploy_dir)
            print("Copied PDB -> " .. path.join(deploy_dir, path.filename(pdb)))
        end

        local dest_ini = path.join(deploy_dir, path.filename(ini))
        if not os.isfile(dest_ini) then
            os.cp(ini, deploy_dir)
            print("Copied INI -> " .. dest_ini)
        else
            print("Kept existing INI -> " .. dest_ini)
        end

        local mcm_src_dir = path.join(os.projectdir(), "mcm", "MCM", "Config", "NoHairClipBack")
        local mcm_dst_dir = path.join(mod_root, "MCM", "Config", "NoHairClipBack")
        local mcm_esp_src = path.join(os.projectdir(), "mcm", "NoHairClipBack.esp")
        if os.isdir(mcm_src_dir) then
            os.mkdir(mcm_dst_dir)
            for _, f in ipairs({ "config.json", "settings.ini" }) do
                local src_f = path.join(mcm_src_dir, f)
                if os.isfile(src_f) then
                    os.cp(src_f, mcm_dst_dir)
                    print("Copied MCM -> " .. path.join(mcm_dst_dir, f))
                end
            end
        end
        if os.isfile(mcm_esp_src) then
            os.cp(mcm_esp_src, mod_root)
            print("Copied ESP -> " .. path.join(mod_root, "NoHairClipBack.esp"))
        end
    end)
