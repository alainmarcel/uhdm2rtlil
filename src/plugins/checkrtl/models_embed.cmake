# Writes models_builtin.inc: the files of models/ as C++ raw strings, for
# models.cc.  cmake -DSRC=<models dir> -DOUT=<file> -P models_embed.cmake
file(GLOB files ${SRC}/*.sv)
list(SORT files)
set(text "// generated from models/*.sv by models_embed.cmake\n")
foreach(f ${files})
  get_filename_component(name ${f} NAME_WE)
  file(READ ${f} body)
  string(APPEND text "{\"${name}\", R\"CHECKRTL_SV(${body})CHECKRTL_SV\"},\n")
endforeach()
file(WRITE ${OUT} "${text}")
