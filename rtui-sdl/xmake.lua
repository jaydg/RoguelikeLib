-- RTUI's console in a window of its own, drawn with SDL3 and SDL3_ttf.
-- The project that includes it requires the packages libsdl3 and
-- libsdl3_ttf.
target("RTUI-SDL")
    set_kind("static")
    set_languages("c++20")
    set_warnings("all", "extra")
    add_deps("RTUI", { public = true })
    add_packages("libsdl3", "libsdl3_ttf", { public = true })

    add_files("**.cppm", { public = true })
