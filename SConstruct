#!/usr/bin/env python

env = SConscript("godot-cpp/SConstruct")

env.Append(CPPPATH=["src/", "thirdparty/meshoptimizer/", "thirdparty/xatlas/"])
sources = (
    Glob("src/*.cpp")
    + Glob("thirdparty/meshoptimizer/*.cpp")
    + ["thirdparty/xatlas/xatlas.cpp"]
)

library = env.SharedLibrary(
    "bin/libgeom_native{}{}".format(env["suffix"], env["SHLIBSUFFIX"]),
    source=sources,
)

Default(library)
