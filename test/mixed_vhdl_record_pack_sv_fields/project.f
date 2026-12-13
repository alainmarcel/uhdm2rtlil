# VHDL wrapper unpacking the instruction into a record and repacking it,
# and routing the outputs through a second record, around an SV core with
# a packed struct inside.  Reference: read_slang of the core alone.
# top: mixed_vhdl_record_pack_sv_fields
# mode: uhdm-only
# simref: svcore.sv fields_core
svcore.sv
top.vhd
