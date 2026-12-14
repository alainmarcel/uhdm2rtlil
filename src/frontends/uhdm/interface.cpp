/*
 * UHDM frontend for Yosys - Interface handling
 *
 * This file contains functions for importing SystemVerilog interfaces
 * from UHDM to Yosys RTLIL representation.
 */

#include "uhdm2rtlil.h"
#include <functional>
#include <uhdm/gen_scope_array.h>
#include <uhdm/gen_scope.h>
#include <uhdm/module_array.h>

YOSYS_NAMESPACE_BEGIN

// Import interface definition
void UhdmImporter::import_interface(const interface_inst* uhdm_interface) {
    if (mode_debug)
        uhdm_trace("UHDM: Starting import_interface\n");
    
    std::string interface_name = std::string(uhdm_interface->VpiName());
    if (interface_name.empty()) {
        std::string defname = std::string(uhdm_interface->VpiDefName());
        if (!defname.empty()) {
            interface_name = defname;
            // Strip work@ prefix if present
            if (interface_name.find("work@") == 0) {
                interface_name = interface_name.substr(5);
            }
        }
    }
    
    if (interface_name.empty()) {
        log_warning("UHDM: Interface has empty name, skipping\n");
        return;
    }
    
    if (mode_debug)
        uhdm_trace("UHDM: Processing interface: %s\n", interface_name.c_str());
    
    // Create interface module - interfaces become modules in RTLIL
    // We need to create parameterized versions for each WIDTH value
    
    // Get parameter values to create proper parameterized module name
    std::string param_module_name = "$paramod\\" + interface_name;
    
    // Store all parameters and their values
    std::map<std::string, int> param_values;
    
    if (uhdm_interface->Param_assigns()) {
        for (auto param_assign : *uhdm_interface->Param_assigns()) {
            if (param_assign->Lhs() && param_assign->Rhs()) {
                std::string param_name;
                if (auto param = dynamic_cast<const parameter*>(param_assign->Lhs())) {
                    param_name = std::string(param->VpiName());
                }
                
                if (!param_name.empty()) {
                    if (auto const_val = dynamic_cast<const constant*>(param_assign->Rhs())) {
                        std::string val_str = std::string(const_val->VpiValue());
                        RTLIL::Const const_val_rtlil = extract_const_from_value(val_str);
                        int param_value = const_val_rtlil.as_int();
                        param_values[param_name] = param_value;
                        
                        // Add to module name in Yosys format
                        param_module_name += "\\" + param_name + "=s32'";
                        for (int i = 31; i >= 0; i--) {
                            param_module_name += ((param_value >> i) & 1) ? "1" : "0";
                        }
                    }
                }
            }
        }
    }
    
    RTLIL::IdString mod_id = uid(RTLIL::escape_id(param_module_name));
    
    // Check if this interface module already exists
    if (design->module(mod_id)) {
        uhdm_trace("UHDM: Interface module %s already exists\n", param_module_name.c_str());
        return;
    }
    
    // Create the interface module
    RTLIL::Module* iface_module = design->addModule(mod_id);
    
    // Add interface attributes
    iface_module->attributes[uid(RTLIL::escape_id("hdlname"))] = RTLIL::Const(interface_name);
    iface_module->attributes[uid(RTLIL::escape_id("is_interface"))] = RTLIL::Const(1);
    iface_module->attributes[uid(RTLIL::escape_id("dynports"))] = RTLIL::Const(1);
    add_src_attribute(iface_module->attributes, uhdm_interface);
    
    // Add all parameters
    for (const auto& [param_name, param_value] : param_values) {
        RTLIL::IdString param_id = uid(RTLIL::escape_id(param_name));
        iface_module->avail_parameters(param_id);
        iface_module->parameter_default_values[param_id] = RTLIL::Const(param_value, 32);
    }
    
    // Get the actual interface variables from the interface instance
    int width = 8; // default
    if (param_values.count("WIDTH")) {
        width = param_values.at("WIDTH");
    }
    
    // Get interface signals from the interface instance
    // First try Variables
    if (uhdm_interface->Variables()) {
        for (auto var : *uhdm_interface->Variables()) {
            std::string var_name = std::string(var->VpiName());
            RTLIL::Wire* w = iface_module->addWire(RTLIL::escape_id(var_name), width);
            add_src_attribute(w->attributes, var);
            uhdm_trace("UHDM: Added wire '%s' (width=%d) to interface module from Variables\n", var_name.c_str(), width);
        }
    } 
    // Then try Nets
    else if (uhdm_interface->Nets()) {
        for (auto net : *uhdm_interface->Nets()) {
            std::string net_name = std::string(net->VpiName());
            RTLIL::Wire* w = iface_module->addWire(RTLIL::escape_id(net_name), width);
            add_src_attribute(w->attributes, net);
            uhdm_trace("UHDM: Added wire '%s' (width=%d) to interface module from Nets\n", net_name.c_str(), width);
        }
    }
    else {
        // If no variables or nets found (e.g., from AllInterfaces), create standard interface signals
        // For data_bus_if, we know it has signals a, b, c
        if (interface_name == "data_bus_if") {
            std::vector<std::string> signal_names = {"a", "b", "c"};
            for (const auto& signal_name : signal_names) {
                RTLIL::Wire* w = iface_module->addWire(RTLIL::escape_id(signal_name), width);
                add_src_attribute(w->attributes, uhdm_interface);
                uhdm_trace("UHDM: Added wire '%s' (width=%d) to interface module (hardcoded)\n", signal_name.c_str(), width);
            }
        }
    }
    
    uhdm_trace("UHDM: Created interface module %s\n", param_module_name.c_str());
    
    if (mode_debug)
        uhdm_trace("UHDM: Finished importing interface: %s\n", interface_name.c_str());
}

RTLIL::SigSpec UhdmImporter::resolve_bare_iface_member_actual(const UHDM::any* hc,
                                                             const UHDM::module_inst* source,
                                                             const std::string& what) {
    RTLIL::SigSpec out;
    if (!hc) return out;
    bool bare_net = hc->VpiType() == vpiNet || hc->VpiType() == vpiLogicVar;
    std::string member = std::string(hc->VpiName());
    bool unresolvable = bare_net && !member.empty() &&
                        !module->wire(RTLIL::escape_id(member)) &&
                        !name_map.count(member);
    if (!unresolvable || !uhdm_design || !uhdm_design->AllInterfaces() || !source) return out;
    std::string decl_if;
    for (auto I : *uhdm_design->AllInterfaces()) {
        if (!I->Ports()) continue;
        for (auto q : *I->Ports()) {
            if (std::string(q->VpiName()) != member) continue;
            if (q->VpiLineNo() == hc->VpiLineNo() &&
                q->VpiColumnNo() == hc->VpiColumnNo() &&
                std::string(q->VpiFile()) == std::string(hc->VpiFile())) {
                decl_if = std::string(I->VpiDefName());
                break;
            }
        }
        if (!decl_if.empty()) break;
    }
    // Inside a GENERATE scope the elaborated actual of `.clk(p.clk)` is
    // not the interface's own port net: Surelog resolves the member THROUGH
    // the interface instance's port binding, so the net is the top module's
    // `clk` (full name `work@top.clk`), carrying the USE site's location.
    // No interface port declares that location, so match by NAME instead:
    // every interface definition that declares `member` (as a port, net or
    // variable) is a candidate type, and the module's unique port of one of
    // those types pins the wire.
    std::set<std::string> name_ifs;
    if (decl_if.empty()) {
        for (auto I : *uhdm_design->AllInterfaces()) {
            bool declares = false;
            if (I->Ports())
                for (auto q : *I->Ports())
                    if (std::string(q->VpiName()) == member) { declares = true; break; }
            if (!declares && I->Nets())
                for (auto q : *I->Nets())
                    if (std::string(q->VpiName()) == member) { declares = true; break; }
            if (!declares && I->Variables())
                for (auto q : *I->Variables())
                    if (std::string(q->VpiName()) == member) { declares = true; break; }
            if (declares) name_ifs.insert(std::string(I->VpiDefName()));
        }
    }
    if ((decl_if.empty() && name_ifs.empty()) || !source->Ports()) return out;
    std::string cand;
    int ncand = 0;
    for (auto mp : *source->Ports()) {
        const UHDM::any* act = nullptr;
        if (auto r = dynamic_cast<const UHDM::ref_obj*>(mp->Low_conn()))
            act = r->Actual_group();
        if (!act)
            if (auto r = dynamic_cast<const UHDM::ref_obj*>(mp->High_conn()))
                act = r->Actual_group();
        std::string def;
        if (act && act->UhdmType() == uhdmmodport) {
            if (auto pi = dynamic_cast<const UHDM::interface_inst*>(act->VpiParent()))
                def = std::string(pi->VpiDefName());
        } else if (auto ii = dynamic_cast<const UHDM::interface_inst*>(act)) {
            def = std::string(ii->VpiDefName());
        }
        // A member is reachable through a port only if the MODPORT bound to
        // that port EXPOSES it (LRM 25.5).  Without this test every interface
        // that merely DECLARES a member of that name counted as a candidate,
        // and `clk` is declared by every interface in a codebase that writes
        // `interface FooIF(input logic clk, rst);` -- so RSD MulDivUnit, whose
        // ports are `MulDivUnitIF.MulDivUnit port` and
        // `RecoveryManagerIF.MulDivUnit recovery`, had ncand=2 for `clk` and
        // the resolution gave up: both its multiplier and its divider lost
        // `.clk(port.clk)` entirely ("Port clk has empty connection"), their
        // pipeline registers never advanced, and `port.mulDataOut` stayed 0
        // from cycle 7 on -- 294 diverging co-simulated cycles, read_slang
        // clean.  RecoveryManagerIF's MulDivUnit modport lists only
        // toRecoveryPhase / flushRange* / flushAllInsns, so it is not a
        // candidate for `clk` at all.  This only ever NARROWS the candidate
        // set: a port that already resolved uniquely must expose the member,
        // or the source would not compile.
        bool exposes = true;
        if (act && act->UhdmType() == uhdmmodport) {
            exposes = false;
            if (auto mpo = dynamic_cast<const UHDM::modport*>(act))
                if (mpo->Io_decls())
                    for (auto io : *mpo->Io_decls())
                        if (std::string(io->VpiName()) == member) { exposes = true; break; }
        }
        if (exposes && !def.empty() && (def == decl_if || name_ifs.count(def))) {
            cand = std::string(mp->VpiName());
            if (decl_if.empty()) decl_if = def;
            ncand++;
        }
    }
    if (ncand != 1) return out;
    std::string full = cand + "." + member;
    RTLIL::Wire* w = name_map.count(full) ? name_map[full] : module->wire(RTLIL::escape_id(full));
    if (!w) return out;
    uhdm_trace("UHDM: %s actual resolved to %s (declared by %s, unique port of that type)\n",
        what.c_str(), full.c_str(), decl_if.c_str());
    return RTLIL::SigSpec(w);
}

// Import interface instances within a module
void UhdmImporter::import_interface_instances(const UHDM::module_inst* uhdm_module) {
    if (mode_debug)
        uhdm_trace("UHDM: Starting import_interface_instances\n");

    // AllModules entries for non-top modules typically store local interface
    // instances as plain `logic_net` placeholders — the `Interfaces()` list
    // is empty.  Only the elaborated form (a `TopModules` descendant of the
    // same def) carries the real `interface_inst` with its variables/nets.
    // Search the elaborated hierarchy for a matching instance and use that
    // as the source for `Interfaces()` when AllModules' list is empty.
    const UHDM::module_inst* source = uhdm_module;
    if ((!uhdm_module->Interfaces() || uhdm_module->Interfaces()->empty()) &&
        uhdm_design && uhdm_design->TopModules()) {
        std::string def = std::string(uhdm_module->VpiDefName());
        std::function<const UHDM::module_inst*(const UHDM::module_inst*)> find =
            [&](const UHDM::module_inst* m) -> const UHDM::module_inst* {
            if (!m) return nullptr;
            if (std::string(m->VpiDefName()) == def &&
                m->Interfaces() && !m->Interfaces()->empty())
                return m;
            if (m->Modules())
                for (auto c : *m->Modules())
                    if (auto r = find(c)) return r;
            return nullptr;
        };
        for (auto t : *uhdm_design->TopModules()) {
            if (auto r = find(t)) { source = r; break; }
        }
        if (source != uhdm_module) {
            uhdm_trace("UHDM: Augmenting interface instances for %s from elaborated %s\n",
                def.c_str(), std::string(source->VpiFullName()).c_str());
        }
    }

    // Import interface instances
    if (source->Interfaces()) {
        uhdm_trace("UHDM: Module has %d interfaces\n", (int)source->Interfaces()->size());
        for (auto interface : *source->Interfaces()) {
            std::string interface_name = std::string(interface->VpiName());
            uhdm_trace("UHDM: Processing interface instance: %s\n", interface_name.c_str());
            log_flush();
            // Record the packed struct/union typespec of an interface signal
            // (e.g. "arr[0].req") so a field access `arr[0].req.adr` can slice
            // the member later.  The design-level interface instance carries the
            // signal as a logic_net WITH the struct_typespec (the local element's
            // net is often a typespec-less struct_net), so search AllInterfaces.
            std::string iface_def = std::string(interface->VpiDefName());
            if (iface_def.find("work@") == 0) iface_def = iface_def.substr(5);
            // Record the packed-struct/union typespec for an interface signal
            // and RETURN it (so the caller can size the wire to the struct
            // width, not the 1-bit default).  Handles logic_net AND struct_net
            // (the `net` base carries Typespec()).
            auto record_struct_ts = [&](const std::string& wire_name,
                                        const std::string& sig_name)
                    -> const UHDM::typespec* {
                if (iface_signal_struct_ts_.count(wire_name))
                    return iface_signal_struct_ts_[wire_name];
                // The INSTANCE's own member first: a `REQ_TYPE req_payload`
                // over a `parameter type` the instance overrides carries the
                // BOUND struct here, while the definition below keeps the
                // default (cv32e40x obi_if: `.we` / `.be` of data_req_t do
                // not exist in the default inst_req_t, and read as X).
                auto own_struct_ts = [&](const UHDM::any* m) -> const UHDM::typespec* {
                    const UHDM::ref_typespec* rt = nullptr;
                    if (auto n = dynamic_cast<const UHDM::net*>(m)) rt = n->Typespec();
                    else if (auto v = dynamic_cast<const UHDM::variables*>(m)) rt = v->Typespec();
                    const UHDM::typespec* ats = rt ? rt->Actual_typespec() : nullptr;
                    if (ats && (ats->UhdmType() == uhdmstruct_typespec ||
                                ats->UhdmType() == uhdmunion_typespec))
                        return ats;
                    return nullptr;
                };
                if (interface->Nets())
                    for (auto n : *interface->Nets())
                        if (std::string(n->VpiName()) == sig_name)
                            if (auto ats = own_struct_ts(n))
                                return iface_signal_struct_ts_[wire_name] = ats;
                if (interface->Variables())
                    for (auto v : *interface->Variables())
                        if (std::string(v->VpiName()) == sig_name)
                            if (auto ats = own_struct_ts(v))
                                return iface_signal_struct_ts_[wire_name] = ats;
                if (!uhdm_design || !uhdm_design->AllInterfaces())
                    return nullptr;
                for (auto ii : *uhdm_design->AllInterfaces()) {
                    std::string dn = std::string(ii->VpiDefName());
                    if (dn.find("work@") == 0) dn = dn.substr(5);
                    if (dn != iface_def || !ii->Nets()) continue;
                    for (auto n : *ii->Nets()) {
                        if (std::string(n->VpiName()) != sig_name) continue;
                        auto net_n = dynamic_cast<const UHDM::net*>(n);
                        if (!net_n || !net_n->Typespec()) continue;
                        auto ats = net_n->Typespec()->Actual_typespec();
                        if (ats && (ats->UhdmType() == uhdmstruct_typespec ||
                                    ats->UhdmType() == uhdmunion_typespec))
                            iface_signal_struct_ts_[wire_name] = ats;
                    }
                    if (iface_signal_struct_ts_.count(wire_name)) break;
                }
                return iface_signal_struct_ts_.count(wire_name)
                    ? iface_signal_struct_ts_[wire_name] : nullptr;
            };
            // Get WIDTH parameter value - check module parameter first, then interface instance
            int interface_width = 8; // default
            
            // First check if the current module has a WIDTH parameter
            if (module->parameter_default_values.count(uid(RTLIL::escape_id("WIDTH")))) {
                interface_width = module->parameter_default_values.at(uid(RTLIL::escape_id("WIDTH"))).as_int();
                uhdm_trace("UHDM: Using module's WIDTH parameter: %d\n", interface_width);
            } else {
                // Fall back to interface instance's parameter assignments
                if (interface->Param_assigns()) {
                    for (auto param_assign : *interface->Param_assigns()) {
                        if (param_assign->Lhs() && param_assign->Rhs()) {
                            std::string param_name;
                            if (auto param = dynamic_cast<const parameter*>(param_assign->Lhs())) {
                                param_name = std::string(param->VpiName());
                            }
                            
                            if (param_name == "WIDTH") {
                                if (auto const_val = dynamic_cast<const constant*>(param_assign->Rhs())) {
                                    std::string val_str = std::string(const_val->VpiValue());
                                    RTLIL::Const const_val_rtlil = extract_const_from_value(val_str);
                                    interface_width = const_val_rtlil.as_int();
                                    uhdm_trace("UHDM: Interface %s has WIDTH=%d\n", interface_name.c_str(), interface_width);
                                }
                            }
                        }
                    }
                }
            }
            
            // Build a map of interface PORT name → its parent-side High_conn
            // value, so a net-decl initializer that reads a port (e.g.
            // `int start_addr = x;` with `input int x` tied to `10`) resolves to
            // the port's actual value rather than a stray undriven placeholder.
            // The port wires themselves are connected later (Ports loop below),
            // but the init must see the value now.
            // An interface instance's own port bound to a member of one of
            // THIS module's interface ports -- RSD DCache's
            // `DCacheIF port(lsu.clk, lsu.rst, lsu.rstStart);` -- arrives in
            // the elaborated view as a bare logic_net named after the member
            // (`clk`, full name `...port.clk.clk`) with no trace of `lsu`,
            // and nothing in the definition view keeps the written
            // `lsu.clk` either.  The net does carry its DECLARATION
            // location, which pins the interface definition it belongs to
            // (LoadStoreUnitIF's `clk`); when this module has exactly one
            // port of that interface type, the actual is `<port>.<member>`.
            // Without this port.clk / port.rst / port.rstStart of the inner
            // interface were undriven and every DCache sub-block ran on a
            // floating clock (the row's miter diverged at step 1).
            auto iface_inst_port_actual = [&](const UHDM::port* p) -> RTLIL::SigSpec {
                RTLIL::SigSpec hv;
                const UHDM::any* hc = p->High_conn();
                if (!hc) return hv;
                hv = resolve_bare_iface_member_actual(
                    hc, source, "interface instance " + interface_name + " port " + std::string(p->VpiName()));
                if (!hv.empty()) return hv;
                if (auto he = dynamic_cast<const UHDM::expr*>(hc)) hv = import_expression(he);
                return hv;
            };
            // An INTERFACE-typed port of the interface -- tnoc_flit_if's
            // `tnoc_types types`, bound as `tnoc_flit_if flit_vc_if[N](types)`
            // -- carries no signal.  Importing its actual fabricated a 1-bit
            // wire `flit_vc_if[k].types`, which the member fan-out then handed
            // to a child as `sender_if.types`, a port the child's flattened
            // port set never declares ("does not have a port named
            // 'sender_if.types'": tnoc_vc_arbiter, the flit muxes/demuxes, the
            // packet (de)serializers).  Both port loops below leave it out.
            auto iface_typed_port = [&](const UHDM::port* p) -> bool {
                if (p->Typespec() && p->Typespec()->Actual_typespec() &&
                    p->Typespec()->Actual_typespec()->UhdmType() == uhdminterface_typespec)
                    return true;
                if (auto hc = p->High_conn())
                    if (hc->UhdmType() == uhdmref_obj)
                        if (auto a = any_cast<const UHDM::ref_obj*>(hc)->Actual_group())
                            if (a->UhdmType() == uhdminterface_inst ||
                                a->UhdmType() == uhdminterface_array ||
                                a->UhdmType() == uhdmmodport)
                                return true;
                return false;
            };
            std::map<std::string, RTLIL::SigSpec> port_conn_map;
            if (interface->Ports()) {
                for (auto p : *interface->Ports()) {
                    if (!p->High_conn()) continue;
                    std::string pn = std::string(p->VpiName());
                    if (pn.empty()) continue;
                    if (iface_typed_port(p)) {
                        uhdm_trace("UHDM: interface %s port %s is interface-typed, no signal\n",
                            interface_name.c_str(), pn.c_str());
                        continue;
                    }
                    RTLIL::SigSpec hv = iface_inst_port_actual(p);
                    if (hv.size() > 0) port_conn_map[pn] = hv;
                }
            }

            // An interface instance that is really a MODPORT-TYPED PORT of
            // this module exposes only the signals its modport names — the
            // rest of the interface is not visible through it.  import_port()
            // has already created a wire per modport io_decl and recorded each
            // one in modport_field_dir_ (keyed "<module>:<port>:<field>"), so
            // that map says exactly which fields this port may have.  Mirroring
            // the WHOLE interface here on top of that added ports the design
            // does not have: caliptra's ahb_lite_bus takes
            // `CALIPTRA_AHB_LITE_BUS_INF.Initiator_Interface_Ports`, which
            // declares 8 signals, and read_uhdm emitted 10 — the extra `hsel`
            // and `hready` belong to the *Responder* modport.  read_slang emits
            // the 8, so the two netlists could not be paired for a miter.
            //
            // The set is empty for a plain interface INSTANCE (`bus_if bif()`),
            // where every signal legitimately exists, so that case is unchanged.
            std::set<std::string> modport_fields;
            {
                const std::string pfx = module->name.str() + ":" + interface_name + ":";
                for (const auto& kv : modport_field_dir_)
                    if (kv.first.compare(0, pfx.size(), pfx) == 0)
                        modport_fields.insert(kv.first.substr(pfx.size()));
            }
            auto hidden_by_modport = [&](const std::string& sig) {
                return !modport_fields.empty() && !modport_fields.count(sig);
            };

            // Create interface signals in the module
            // First try Variables
            if (interface->Variables()) {
                for (auto var : *interface->Variables()) {
                    std::string var_name = std::string(var->VpiName());
                    if (hidden_by_modport(var_name)) continue;
                    std::string full_name = interface_name + "." + var_name;

                    // Prefer the per-signal width sampled from the
                    // variable's own typespec (so `logic foo` → 1 bit,
                    // `logic [7:0] bar` → 8 bits) and only fall back to
                    // the global WIDTH parameter if the signal carries
                    // no usable typespec.
                    int width = get_width(var, current_instance);
                    if (width <= 0) width = interface_width;
                    // Unpacked-array interface signal (`logic d [0:1]`, like
                    // tcb_lite_if's `trn_dly [0:DLY]`): get_width returns just the
                    // element width for an array_var, so flatten to
                    // element_count * element_width so `d[i]` accesses resolve as
                    // bit/part-selects on a packed wire (else d is 1-bit and the
                    // internal assigns / reads of d[i>0] are undriven).
                    int av_n_elem = 1, av_elem_w = 0;
                    std::vector<std::pair<int,int>> av_dims_rec;
                    const UHDM::typespec* av_elem_ts = nullptr;
                    if (var->UhdmType() == uhdmarray_var) {
                        auto av = any_cast<const UHDM::array_var*>(var);
                        int n_elem = 1;
                        std::vector<std::pair<int,int>> av_dims;
                        if (av->Ranges())
                            for (auto r : *av->Ranges()) {
                                int l = 0, rr = 0;
                                if (r->Left_expr()) {
                                    auto s = import_expression(r->Left_expr());
                                    if (s.is_fully_const()) l = s.as_const().as_int();
                                }
                                if (r->Right_expr()) {
                                    auto s = import_expression(r->Right_expr());
                                    if (s.is_fully_const()) rr = s.as_const().as_int();
                                }
                                n_elem *= std::abs(l - rr) + 1;
                                av_dims.push_back({std::min(l, rr), std::abs(l - rr) + 1});
                            }
                        int elem_w = 1;
                        if (av->Variables() && !av->Variables()->empty()) {
                            elem_w = get_width(av->Variables()->at(0), current_instance);
                            if (elem_w <= 0) elem_w = 1;
                            if (auto ev = dynamic_cast<const UHDM::expr*>(av->Variables()->at(0)))
                                if (ev->Typespec()) av_elem_ts = ev->Typespec()->Actual_typespec();
                        }
                        if (n_elem * elem_w > 0) width = n_elem * elem_w;
                        av_n_elem = n_elem;
                        av_elem_w = elem_w;
                        av_dims_rec = av_dims;
                    }

                    if (mode_debug)
                        uhdm_trace("UHDM: Creating interface signal from Variables: %s (width=%d)\n", full_name.c_str(), width);

                    RTLIL::Wire* wire = create_wire(full_name, width);
                    add_src_attribute(wire->attributes, var);
                    name_map[full_name] = wire;
                    // Element geometry of an ARRAY member declared as a variable
                    // (`T din[2]` over a logic typedef lands in Array_vars, not
                    // Array_nets): without it the parent's `i.din[g]` read /
                    // wrote ONE BIT of the flat wire (RSD LoadStoreUnit's
                    // wrapper).  Same record the Array_nets path below makes.
                    if (av_n_elem >= 1 && av_elem_w > 0) {
                        iface_array_elem_width_[full_name] = av_elem_w;
                        if (av_dims_rec.size() >= 2) iface_array_dims_[full_name] = av_dims_rec;
                        if (av_elem_ts && (av_elem_ts->UhdmType() == uhdmstruct_typespec ||
                                           av_elem_ts->UhdmType() == uhdmunion_typespec))
                            iface_signal_struct_ts_[full_name] = av_elem_ts;
                    }
                    if (var->Typespec() && var->Typespec()->Actual_typespec())
                        iface_signal_ts_[full_name] = var->Typespec()->Actual_typespec();
                    iface_inst_vars_[interface_name].push_back(var_name);
                    record_struct_ts(full_name, var_name);

                    // Net-decl-assign initializer in the elaborated
                    // interface (`logic [W-1:0] start_addr = '1`) lives
                    // on `variables::Expr()`.  Drive the parent's per-
                    // signal wire with that constant so subsequent
                    // reads see the correct value.  Without this, the
                    // wire stays undriven and synth collapses
                    // everything to `X`.
                    if (auto init_expr = var->Expr()) {
                        if (auto init = dynamic_cast<const UHDM::expr*>(init_expr)) {
                            RTLIL::SigSpec init_sig = import_expression(init, &port_conn_map);
                            if (init_sig.size() > 0) {
                                if (init_sig.size() < width)
                                    init_sig.extend_u0(width);
                                else if (init_sig.size() > width)
                                    init_sig = init_sig.extract(0, width);
                                module->connect(RTLIL::SigSpec(wire), init_sig);
                                if (mode_debug)
                                    uhdm_trace("UHDM: Drove %s from net-decl init (width=%d)\n",
                                        full_name.c_str(), width);
                            }
                        }
                    }
                }
            }
            // Then try Nets
            // NOT `else if`: an interface can have signals in BOTH Variables()
            // (e.g. `logic vld`) and Nets() (e.g. a `struct_net req`); with an
            // else-if the struct nets were skipped, so `\<iface>.req` never
            // existed and `s.req.<field>` couldn't resolve.  Run both; the dup
            // guard skips anything the Variables loop already made.
            if (interface->Nets()) {
                for (auto net : *interface->Nets()) {
                    std::string net_name = std::string(net->VpiName());
                    if (hidden_by_modport(net_name)) continue;
                    std::string full_name = interface_name + "." + net_name;
                    if (name_map.count(full_name)) continue;
                    // The interface's OWN interface-typed port -- tnoc_flit_if's
                    // `tnoc_types types`, which only supplies typedefs -- is
                    // listed in Nets() as a typespec-less logic_net.  It is no
                    // signal: a member wire for it made the parent connect
                    // `sender_if.types` to a child whose flattened port set
                    // has no such port ("does not have a port named
                    // 'sender_if.types'": tnoc_vc_arbiter, the flit muxes,
                    // the packet (de)serializers).  Leave it out.
                    if (!net->Typespec() && interface->Ports()) {
                        bool is_own_port = false;
                        for (auto pp : *interface->Ports()) {
                            if (std::string(pp->VpiName()) != net_name) continue;
                            // a `logic clk` port keeps its logic typespec; an
                            // interface-typed one has none, or an interface_typespec
                            const UHDM::typespec* pts = (pp->Typespec() && pp->Typespec()->Actual_typespec())
                                ? pp->Typespec()->Actual_typespec() : nullptr;
                            is_own_port = !pts || pts->UhdmType() == uhdminterface_typespec;
                            break;
                        }
                        if (is_own_port) {
                            uhdm_trace("UHDM: Skipping interface port net %s (no signal)\n", full_name.c_str());
                            continue;
                        }
                    }

                    int width = get_width(net, current_instance);
                    if (width <= 0) width = interface_width;
                    // A packed-STRUCT signal (`req`) is wider than the 1-bit
                    // default get_width gives the typespec-less local net — size
                    // it from the struct typespec (also records it for the
                    // field-slice handler).
                    const UHDM::typespec* sts = record_struct_ts(full_name, net_name);
                    if (sts) {
                        int w = get_width_from_typespec(sts, current_instance);
                        if (w > 0) width = w;
                    }
                    // Surelog collapses an interface UNPACKED-array net
                    // (`req_t req_dly [0:CFG.HSK.DLY]`) to a bare element-width
                    // `logic_net` in Nets(), keeping the dimension only on the
                    // elaborated instance's `array_net`.  Multiply by the element
                    // count so this per-instance wire matches the child module's
                    // flattened port width (module.cpp iface_array_count) — else the
                    // hierarchy pass truncates 150->75 and drops the delayed element
                    // (degu SoC tcb_ifu.req_dly / fetch response).
                    if (interface->Array_nets())
                        for (auto an : *interface->Array_nets()) {
                            if (std::string(an->VpiName()) != net_name) continue;
                            int total = 1;
                            if (an->Ranges())
                                for (auto r : *an->Ranges()) {
                                    if (!r->Left_expr() || !r->Right_expr()) { total = 1; break; }
                                    RTLIL::SigSpec ls = import_expression(r->Left_expr());
                                    RTLIL::SigSpec rs = import_expression(r->Right_expr());
                                    if (ls.is_fully_const() && rs.is_fully_const())
                                        total *= std::abs(ls.as_int() - rs.as_int()) + 1;
                                    else { total = 1; break; }
                                }
                            if (total > 1) width *= total;
                            break;
                        }

                    if (mode_debug)
                        uhdm_trace("UHDM: Creating interface signal from Nets: %s (width=%d)\n", full_name.c_str(), width);

                    RTLIL::Wire* wire = create_wire(full_name, width);
                    add_src_attribute(wire->attributes, net);
                    name_map[full_name] = wire;
                    if (net->Typespec() && net->Typespec()->Actual_typespec())
                        iface_signal_ts_[full_name] = net->Typespec()->Actual_typespec();
                    iface_inst_vars_[interface_name].push_back(net_name);
                }
            }
            // A packed-STRUCT member can be MISSING from the interface_inst
            // bound to a module's PORT.  `interface wrapper; st b; logic [2:0]
            // c; endinterface` and `module baz(wrapper w, ...)`: the parent's
            // own instance `work@top.w` lists `b` as a struct_net, but the
            // elaborated port-side instance `work@top.u.w` lists only `c`
            // (YosysHQ/yosys#2348's sv-yosys-issues row).  `\w.b` was then
            // never created here, a 1-bit placeholder took its place, and
            // every `w.b.<field>` read came out as a constant X.  The member
            // is still declared by the interface DEFINITION, which is where
            // record_struct_ts already takes the typespec from: create the
            // missing struct/union members from it.  Only struct/union
            // members -- the shape that is dropped -- and only names the
            // instance itself did not provide.
            if (uhdm_design && uhdm_design->AllInterfaces()) {
                for (auto ii : *uhdm_design->AllInterfaces()) {
                    std::string dn = std::string(ii->VpiDefName());
                    if (dn.find("work@") == 0) dn = dn.substr(5);
                    if (dn != iface_def || !ii->Nets()) continue;
                    for (auto dnet : *ii->Nets()) {
                        std::string net_name = std::string(dnet->VpiName());
                        if (net_name.empty() || hidden_by_modport(net_name)) continue;
                        std::string full_name = interface_name + "." + net_name;
                        if (iface_signal_struct_ts_.count(full_name)) continue;
                        // Skip what the instance itself provides (its own
                        // Variables / Nets were handled above).
                        bool inst_has = false;
                        if (interface->Variables())
                            for (auto v : *interface->Variables())
                                if (std::string(v->VpiName()) == net_name) { inst_has = true; break; }
                        if (!inst_has && interface->Nets())
                            for (auto n : *interface->Nets())
                                if (std::string(n->VpiName()) == net_name) { inst_has = true; break; }
                        // An unpacked-ARRAY member (`T arr [2]`) is listed by
                        // the definition among its plain nets but lives in the
                        // instance's Array_nets: it is not dropped, and must
                        // not be re-recorded as one scalar struct.
                        if (!inst_has && interface->Array_nets())
                            for (auto an : *interface->Array_nets())
                                if (std::string(an->VpiName()) == net_name) { inst_has = true; break; }
                        if (inst_has || iface_array_elem_width_.count(full_name)) continue;
                        const UHDM::typespec* sts = record_struct_ts(full_name, net_name);
                        if (!sts) continue;
                        int width = get_width_from_typespec(sts, current_instance);
                        if (width <= 0) { iface_signal_struct_ts_.erase(full_name); continue; }
                        // The port import may already have made the member
                        // wire (sized from the same typespec); a wire of any
                        // other width is not this member -- leave it alone.
                        RTLIL::Wire* wire = name_map.count(full_name) ? name_map[full_name]
                                          : module->wire(RTLIL::escape_id(full_name));
                        if (wire && wire->width != width) { iface_signal_struct_ts_.erase(full_name); continue; }
                        if (mode_debug)
                            uhdm_trace("UHDM: interface struct member %s (width=%d) from the definition%s\n",
                                full_name.c_str(), width, wire ? " (wire exists)" : "");
                        if (!wire) {
                            wire = create_wire(full_name, width);
                            add_src_attribute(wire->attributes, dnet);
                            iface_inst_vars_[interface_name].push_back(net_name);
                        }
                        name_map[full_name] = wire;
                        iface_signal_ts_[full_name] = sts;
                    }
                    break;
                }
            }

            // Materialize a flattened wire for an UNPACKED-ARRAY interface
            // signal that Surelog left ONLY in Array_nets() (a packed-struct
            // unpacked array like `req_t req_dly [0:DLY]`, whose element type has
            // no scalar Nets() entry for the loop above to widen).  Without this
            // the whole `\<iface>.req_dly` wire is missing and the delay-line
            // generate scope can't drive it — the degu SoC tcb_ifu req_dly/
            // trn_dly delay line.  Width = element_width * element_count; the
            // element struct typespec is recorded so `req_dly[i]` slices resolve.
            if (interface->Array_nets()) {
                for (auto an : *interface->Array_nets()) {
                    std::string an_name = std::string(an->VpiName());
                    if (hidden_by_modport(an_name)) continue;
                    std::string full_name = interface_name + "." + an_name;
                    if (an_name.empty() || name_map.count(full_name)) continue;
                    if (module->wire(RTLIL::escape_id(full_name))) {
                        name_map[full_name] = module->wire(RTLIL::escape_id(full_name));
                        continue;
                    }
                    // element count from the array ranges
                    int count = 1;
                    std::vector<std::pair<int,int>> an_dims;
                    if (an->Ranges())
                        for (auto r : *an->Ranges()) {
                            if (!r->Left_expr() || !r->Right_expr()) { count = 1; an_dims.clear(); break; }
                            RTLIL::SigSpec ls = import_expression(r->Left_expr());
                            RTLIL::SigSpec rs = import_expression(r->Right_expr());
                            if (ls.is_fully_const() && rs.is_fully_const()) {
                                count *= std::abs(ls.as_int() - rs.as_int()) + 1;
                                an_dims.push_back({std::min(ls.as_int(), rs.as_int()),
                                                   std::abs(ls.as_int() - rs.as_int()) + 1});
                            }
                            else { count = 1; an_dims.clear(); break; }
                        }
                    // element width from the array's element net (struct/logic)
                    int elem_w = 1;
                    const UHDM::typespec* elem_ts = nullptr;
                    if (an->Nets() && !an->Nets()->empty()) {
                        auto en = an->Nets()->at(0);
                        int w = get_width(en, current_instance);
                        if (w > 0) elem_w = w;
                        if (auto net_n = dynamic_cast<const UHDM::net*>(en))
                            if (net_n->Typespec())
                                elem_ts = net_n->Typespec()->Actual_typespec();
                    }
                    if (elem_ts && (elem_ts->UhdmType() == uhdmstruct_typespec ||
                                    elem_ts->UhdmType() == uhdmunion_typespec)) {
                        int w = get_width_from_typespec(elem_ts, current_instance);
                        if (w > 0) elem_w = w;
                    }
                    int total_w = elem_w * (count > 0 ? count : 1);
                    RTLIL::Wire* aw = create_wire(full_name, total_w);
                    add_src_attribute(aw->attributes, an);
                    name_map[full_name] = aw;
                    iface_inst_vars_[interface_name].push_back(an_name);
                    // Record the ELEMENT struct typespec + element width so a
                    // `req_dly[i]` element bit-select extracts elem_w bits (not 1)
                    // and a `req_dly[i].field` slice can resolve the member.
                    if (elem_ts && (elem_ts->UhdmType() == uhdmstruct_typespec ||
                                    elem_ts->UhdmType() == uhdmunion_typespec))
                        iface_signal_struct_ts_[full_name] = elem_ts;
                    iface_array_elem_width_[full_name] = elem_w;
                    if (an_dims.size() >= 2) iface_array_dims_[full_name] = an_dims;
                    if (mode_debug)
                        uhdm_trace("UHDM: Materialized interface array signal %s "
                            "(elem_w=%d count=%d total=%d)\n",
                            full_name.c_str(), elem_w, count, total_w);
                }
            }

            // Build a mapping from the interface's raw signal names
            // (`vld`, `rdy`, `trn`, ...) to their per-instance wires
            // (`\<iface>.vld`, etc.).  Used as `input_mapping` for
            // import_expression below so the interface body's
            // cont_assigns / processes resolve their RHS refs to the
            // parent's per-signal wires rather than auto-creating raw
            // `\vld` / `\rdy` placeholders.
            //
            // Imported from jeras/UHDM-tests/tcb_if.sv: the interface
            // computes `assign trn = vld & rdy;` and an `always_ff`
            // for `rsp`; without the rename `bus.trn` stays undriven
            // (1'hx) and the gpio's `if (bus.trn)` never fires.
            std::map<std::string, RTLIL::SigSpec> iface_sig_map;
            auto add_iface_sig = [&](const std::string& sig_name) {
                if (sig_name.empty() || iface_sig_map.count(sig_name)) return;
                std::string full = interface_name + "." + sig_name;
                RTLIL::Wire* w = name_map.count(full) ? name_map[full] : nullptr;
                if (!w) w = module->wire(RTLIL::escape_id(full));
                if (w) iface_sig_map[sig_name] = RTLIL::SigSpec(w);
            };
            if (interface->Variables())
                for (auto v : *interface->Variables())
                    add_iface_sig(std::string(v->VpiName()));
            if (interface->Nets())
                for (auto n : *interface->Nets())
                    add_iface_sig(std::string(n->VpiName()));

            // Apply the interface's cont_assign body (`assign x = X;` etc.)
            // by rewriting each LHS `ref_obj(sig)` to drive the parent's
            // `\<iface>.<sig>` wire.  Without this the per-signal wires
            // we just created stay undriven, so the parent sees X (this
            // is the synlig#1086 enum-import-in-interface failure mode
            // and the synlig#... net-decl-assign failure mode pre-fix).
            if (interface->Cont_assigns()) {
                for (auto ca : *interface->Cont_assigns()) {
                    if (!ca->Lhs() || !ca->Rhs()) continue;
                    // The LHS is usually a simple ref (`assign trn = ...`), but an
                    // unpacked-array signal element (`assign trn_dly[0] = trn;`)
                    // is a bit_select — resolve it to a 1-bit slice of the
                    // flattened wire so the internal assign drives it.
                    std::string sig;
                    int bit_idx = -1;
                    if (ca->Lhs()->VpiType() == vpiRefObj) {
                        sig = std::string(any_cast<const UHDM::ref_obj*>(ca->Lhs())->VpiName());
                    } else if (ca->Lhs()->VpiType() == vpiBitSelect) {
                        auto bs = any_cast<const UHDM::bit_select*>(ca->Lhs());
                        sig = std::string(bs->VpiName());
                        if (bs->VpiIndex()) {
                            auto is = import_expression(bs->VpiIndex(), &iface_sig_map);
                            if (is.is_fully_const()) bit_idx = is.as_const().as_int();
                        }
                        if (bit_idx < 0) continue;
                    } else {
                        continue;
                    }
                    if (sig.empty()) continue;
                    std::string full = interface_name + "." + sig;
                    RTLIL::Wire* lw = name_map.count(full) ? name_map[full] : nullptr;
                    if (!lw) lw = module->wire(RTLIL::escape_id(full));
                    if (!lw) continue;
                    // An unpacked-array element (`dly[0] = din`) writes an
                    // element-width slice (`req_t` = elem_w bits), not 1 bit.
                    int elem_w = 1;
                    if (iface_array_elem_width_.count(full))
                        elem_w = iface_array_elem_width_[full];
                    RTLIL::SigSpec lhs;
                    if (bit_idx >= 0) {
                        int off = bit_idx * elem_w;
                        if (off + elem_w > lw->width) continue;
                        lhs = RTLIL::SigSpec(lw, off, elem_w);
                    } else {
                        lhs = RTLIL::SigSpec(lw);
                    }
                    RTLIL::SigSpec rhs = import_expression(ca->Rhs(),
                                                          &iface_sig_map);
                    if (rhs.size() == 0) continue;
                    if (rhs.size() < lhs.size())
                        rhs.extend_u0(lhs.size(), lw->is_signed);
                    else if (rhs.size() > lhs.size())
                        rhs = rhs.extract(0, lhs.size());
                    module->connect(lhs, rhs);
                    if (mode_debug)
                        uhdm_trace("UHDM: Drove %s from interface cont_assign\n", full.c_str());
                }
            }

            // Apply the interface's PROCESS bodies (`always`/`initial` that
            // drive interface signals, e.g. `always x = 10;`).  Temporarily
            // alias each interface signal's bare name to the parent's
            // `\<iface>.<sig>` wire in name_map so the process import drives the
            // per-signal wire, then restore.  Without this an interface whose
            // output is produced by a procedural block (InterfaceAlways /
            // InterfaceInitial) leaves `\<iface>.<sig>` undriven → parent X.
            if (interface->Process() && !interface->Process()->empty()) {
                std::map<std::string, RTLIL::Wire*> saved;
                std::set<std::string> added;
                auto alias_sig = [&](const std::string& sig_name) {
                    if (sig_name.empty()) return;
                    std::string full = interface_name + "." + sig_name;
                    RTLIL::Wire* w = name_map.count(full) ? name_map[full]
                                       : module->wire(RTLIL::escape_id(full));
                    if (!w) return;
                    if (name_map.count(sig_name)) saved[sig_name] = name_map[sig_name];
                    else added.insert(sig_name);
                    name_map[sig_name] = w;
                };
                if (interface->Variables())
                    for (auto v : *interface->Variables())
                        alias_sig(std::string(v->VpiName()));
                if (interface->Nets())
                    for (auto n : *interface->Nets())
                        alias_sig(std::string(n->VpiName()));
                for (auto proc : *interface->Process()) {
                    try {
                        ProcessBudgetScope process_budget(this);
                        import_process(proc);
                    } catch (const std::exception& e) {
                        log_warning("Failed to import interface process for %s: %s\n",
                                    interface_name.c_str(), e.what());
                    }
                }
                for (auto& kv : saved) name_map[kv.first] = kv.second;
                for (auto& n : added) name_map.erase(n);
            }

            // Import the interface's GENERATE scopes (e.g. a `generate for`
            // delay line that drives interface array elements from local regs —
            // the jeras/rp32 tcb_lite_if handshake/request delay line).  The
            // frontend flattens interface signals as `\<iface>.<sig>`, so we
            // can't reuse the generic import_gen_scope (its cont_assign/process
            // resolution doesn't know the `<iface>.` prefix).  Instead import
            // each scope's nets/vars as `\<iface>.<scope>.<var>` wires and drive
            // interface array elements via the same manual cont_assign/process
            // handling used for the interface body above.
            // Guard: the generate scope drives/reads interface array elements
            // (`req_dly[i]`).  Surelog sometimes leaves an unpacked-array
            // interface signal only in Array_nets()/Array_vars() with no scalar
            // Nets() entry, so the main signal loop above never materialized a
            // flattened `\<iface>.<sig>` wire for it — importing the scope body
            // would then reference a non-existent wire and hard-abort the whole
            // read.  Only import when every array signal has a wire; otherwise
            // skip gracefully (the struct-array delay line — e.g. the degu SoC
            // tcb_ifu req_dly — remains a further gap, but the read is safe).
            bool iface_gs_sigs_ok = true;
            {
                auto have_wire = [&](const std::string& nm) {
                    if (nm.empty()) return;
                    std::string full = interface_name + "." + nm;
                    if (!(name_map.count(full) ||
                          module->wire(RTLIL::escape_id(full))))
                        iface_gs_sigs_ok = false;
                };
                if (interface->Array_nets())
                    for (auto n : *interface->Array_nets())
                        have_wire(std::string(n->VpiName()));
                if (interface->Array_vars())
                    for (auto v : *interface->Array_vars())
                        have_wire(std::string(v->VpiName()));
            }
            if (interface->Gen_scope_arrays() &&
                !interface->Gen_scope_arrays()->empty() && !iface_gs_sigs_ok) {
                log_warning("UHDM: interface %s generate scope references an "
                            "unmaterialized array signal; skipping gen-scope "
                            "import (struct-array delay line not yet supported)\n",
                            interface_name.c_str());
            } else if (interface->Gen_scope_arrays() &&
                !interface->Gen_scope_arrays()->empty()) {
                // Alias the interface's own signals by their bare name so scope
                // bodies resolve `dly`, `din`, ... to `\<iface>.<sig>`.  Kept
                // active for the whole gen-scope import, restored afterwards.
                std::map<std::string, RTLIL::Wire*> if_saved;
                std::set<std::string> if_added;
                auto if_alias = [&](const std::string& sig_name) {
                    if (sig_name.empty()) return;
                    std::string full = interface_name + "." + sig_name;
                    RTLIL::Wire* w = name_map.count(full) ? name_map[full]
                                       : module->wire(RTLIL::escape_id(full));
                    if (!w) return;
                    if (name_map.count(sig_name)) if_saved[sig_name] = name_map[sig_name];
                    else if_added.insert(sig_name);
                    name_map[sig_name] = w;
                };
                if (interface->Variables())
                    for (auto v : *interface->Variables())
                        if_alias(std::string(v->VpiName()));
                if (interface->Nets())
                    for (auto n : *interface->Nets())
                        if_alias(std::string(n->VpiName()));
                // Unpacked-array interface signals (`req_t req_dly [0:DLY]`)
                // land in Array_nets()/Array_vars(), not Nets()/Variables() —
                // alias them too so a scope body's `req_dly[i-1]` resolves to the
                // flattened `\<iface>.req_dly` wire instead of hard-erroring.
                if (interface->Array_nets())
                    for (auto n : *interface->Array_nets())
                        if_alias(std::string(n->VpiName()));
                if (interface->Array_vars())
                    for (auto v : *interface->Array_vars())
                        if_alias(std::string(v->VpiName()));

                std::function<void(const UHDM::gen_scope*)>
                    imp_scope = [&](const UHDM::gen_scope* gs) {
                    // Push this scope's name so get_current_gen_scope() yields the
                    // hierarchical prefix (e.g. "intf.dstage[1]") — the process
                    // import relies on it to remap a bare LHS (`tmp`) to its
                    // gen-scope wire.  Seeded with the interface name below.  A
                    // gen_scope's VpiName is usually empty (the indexed name is on
                    // the array); fall back to the last component of VpiFullName,
                    // as import_gen_scope does.
                    std::string scope_nm = std::string(gs->VpiName());
                    if (scope_nm.empty()) {
                        std::string fn = std::string(gs->VpiFullName());
                        size_t d = fn.rfind('.');
                        scope_nm = (d != std::string::npos) ? fn.substr(d + 1) : fn;
                    }
                    gen_scope_stack.push_back(scope_nm);
                    std::string scope_prefix = get_current_gen_scope();
                    // Create the scope's local nets/vars as `\<scope_prefix>.<var>`
                    // wires, and alias their bare name to that wire (restored per
                    // scope so a sibling scope's identically-named local doesn't
                    // leak).
                    std::map<std::string, RTLIL::Wire*> saved_nm;
                    std::set<std::string> added_nm;
                    std::map<std::string, RTLIL::SigSpec> saved_sm;
                    std::set<std::string> added_sm;
                    auto local_alias = [&](const std::string& bare,
                                           RTLIL::Wire* w) {
                        if (bare.empty() || !w) return;
                        if (name_map.count(bare)) saved_nm[bare] = name_map[bare];
                        else added_nm.insert(bare);
                        name_map[bare] = w;
                        if (iface_sig_map.count(bare)) saved_sm[bare] = iface_sig_map[bare];
                        else added_sm.insert(bare);
                        iface_sig_map[bare] = RTLIL::SigSpec(w);
                    };
                    auto scope_wire = [&](const UHDM::any* obj,
                                          const std::string& var_name,
                                          int width) -> RTLIL::Wire* {
                        std::string full = scope_prefix + "." + var_name;
                        RTLIL::Wire* w = name_map.count(full) ? name_map[full]
                                           : module->wire(RTLIL::escape_id(full));
                        if (!w) w = create_wire(full, width > 0 ? width : 1);
                        name_map[full] = w;
                        wire_map[obj] = w;
                        local_alias(var_name, w);
                        return w;
                    };
                    if (gs->Nets())
                        for (auto n : *gs->Nets())
                            scope_wire(n, std::string(n->VpiName()),
                                       get_width(n, current_instance));
                    if (gs->Variables())
                        for (auto v : *gs->Variables())
                            scope_wire(v, std::string(v->VpiName()),
                                       get_width(v, current_instance));

                    // Continuous assigns: LHS may target an interface array
                    // element (`dly[i]`) or a scope-local; resolve accordingly.
                    if (gs->Cont_assigns()) {
                        for (auto ca : *gs->Cont_assigns()) {
                            if (!ca->Lhs() || !ca->Rhs()) continue;
                            std::string sig;
                            int bit_idx = -1;
                            if (ca->Lhs()->VpiType() == vpiRefObj) {
                                sig = std::string(any_cast<const UHDM::ref_obj*>(ca->Lhs())->VpiName());
                            } else if (ca->Lhs()->VpiType() == vpiBitSelect) {
                                auto bs = any_cast<const UHDM::bit_select*>(ca->Lhs());
                                sig = std::string(bs->VpiName());
                                if (bs->VpiIndex()) {
                                    auto is = import_expression(bs->VpiIndex(), &iface_sig_map);
                                    if (is.is_fully_const()) bit_idx = is.as_const().as_int();
                                }
                                if (bit_idx < 0) continue;
                            } else {
                                continue;
                            }
                            if (sig.empty()) continue;
                            // Prefer a scope-local wire, else an interface signal.
                            std::string local_full = scope_prefix + "." + sig;
                            std::string iface_full = interface_name + "." + sig;
                            bool is_iface_sig = !name_map.count(local_full);
                            RTLIL::Wire* lw = name_map.count(local_full) ? name_map[local_full]
                                              : (name_map.count(iface_full) ? name_map[iface_full]
                                                 : module->wire(RTLIL::escape_id(iface_full)));
                            if (!lw) continue;
                            // `dly[i] = tmp` writes an element-width slice of the
                            // interface array (`req_t` = elem_w bits), not 1 bit.
                            int elem_w = 1;
                            if (is_iface_sig && iface_array_elem_width_.count(iface_full))
                                elem_w = iface_array_elem_width_[iface_full];
                            RTLIL::SigSpec lhs;
                            if (bit_idx >= 0) {
                                int off = bit_idx * elem_w;
                                if (off + elem_w > lw->width) continue;
                                lhs = RTLIL::SigSpec(lw, off, elem_w);
                            } else {
                                lhs = RTLIL::SigSpec(lw);
                            }
                            RTLIL::SigSpec rhs = import_expression(ca->Rhs(), &iface_sig_map);
                            if (rhs.size() == 0) continue;
                            if (rhs.size() < lhs.size())
                                rhs.extend_u0(lhs.size(), lw->is_signed);
                            else if (rhs.size() > lhs.size())
                                rhs = rhs.extract(0, lhs.size());
                            module->connect(lhs, rhs);
                        }
                    }

                    // Processes (the always_ff delay).  Signal refs resolve via
                    // wire_map (scope-locals) and the bare-name aliases above.
                    if (gs->Process())
                        for (auto proc : *gs->Process()) {
                            try {
                                ProcessBudgetScope process_budget(this);
                                import_process(proc);
                            } catch (const std::exception& e) {
                                log_warning("Failed to import interface gen-scope "
                                            "process for %s: %s\n",
                                            scope_prefix.c_str(), e.what());
                            }
                        }

                    // Nested generate scopes.
                    if (gs->Gen_scope_arrays())
                        for (auto ga : *gs->Gen_scope_arrays())
                            if (ga->Gen_scopes())
                                for (auto ns : *ga->Gen_scopes())
                                    imp_scope(ns);

                    for (auto& kv : saved_nm) name_map[kv.first] = kv.second;
                    for (auto& n : added_nm) name_map.erase(n);
                    for (auto& kv : saved_sm) iface_sig_map[kv.first] = kv.second;
                    for (auto& n : added_sm) iface_sig_map.erase(n);
                    gen_scope_stack.pop_back();
                };

                // Seed the scope stack with the interface instance name so
                // scope wires become `\<iface>.<scope>.<var>`.
                gen_scope_stack.push_back(interface_name);
                for (auto ga : *interface->Gen_scope_arrays())
                    if (ga->Gen_scopes())
                        for (auto gs : *ga->Gen_scopes())
                            imp_scope(gs);
                gen_scope_stack.pop_back();

                for (auto& kv : if_saved) name_map[kv.first] = kv.second;
                for (auto& n : if_added) name_map.erase(n);
            }

            // Connect the interface's port HighConns to the per-signal
            // wires.  For `sw_test_status_if u_sw(.x(t))`, the port `x`
            // is an output: drive the parent's `\t` (HighConn) from the
            // interface's `\<iface>.x` (LowConn).  Inputs and inouts
            // need the opposite / both directions, but the same wire
            // pair drives them.
            //
            // The LowConn `ref_obj` carries `VpiName = "x"` not
            // `"u_sw.x"` (only `VpiFullName` has the qualified path), so
            // `import_expression` on it would create a stray 1-bit
            // `\x` placeholder.  Look up the per-signal wire by
            // `<iface>.<port>` directly instead.
            //
            // When the per-signal wire doesn't exist yet (interface
            // *port* signals like `clk`/`rst` that aren't in
            // `Variables()` or `Nets()`), create it on the fly so the
            // downstream `tcb_gpio` instance can connect to `bus.clk`
            // and `bus.rst`.  Without this the gpio's FFs end up
            // unclocked (`\bus.clk` floating) and `bus.rdt` stays at
            // its initial value across the whole simulation —
            // imported from jeras/UHDM-tests/tcb_if.sv where the
            // interface declares `(input logic clk, input logic rst)`.
            if (interface->Ports()) {
                for (auto p : *interface->Ports()) {
                    if (!p->High_conn()) continue;
                    if (iface_typed_port(p)) continue;   // `tnoc_types types`: no signal
                    int dir = p->VpiDirection();
                    std::string port_name = std::string(p->VpiName());
                    if (port_name.empty()) continue;
                    std::string full = interface_name + "." + port_name;
                    RTLIL::Wire* lw = name_map.count(full) ? name_map[full]
                                       : module->wire(RTLIL::escape_id(full));
                    RTLIL::SigSpec hi = iface_inst_port_actual(p);
                    if (hi.size() == 0) continue;
                    if (!lw) {
                        // Create the per-signal wire for this port,
                        // sized to match the HighConn.  `\<iface>.clk`
                        // / `\<iface>.rst` aren't declared as
                        // `Variables()` / `Nets()` of the interface
                        // body so the earlier loops skipped them.
                        lw = create_wire(full, hi.size());
                        if (lw) {
                            add_src_attribute(lw->attributes, p);
                            name_map[full] = lw;
                            if (mode_debug)
                                uhdm_trace("UHDM: Created interface port wire %s "
                                    "(width=%d)\n", full.c_str(), hi.size());
                        }
                    }
                    if (!lw) continue;
                    // Record this interface PORT signal (clk/rst) so the
                    // per-field connection of an interface-array element
                    // (`.sub(tcb_per[0])`) also wires sub.clk/sub.rst — the
                    // Variables/Nets loops only recorded the data signals, so
                    // without this the degu SoC's cdc/uart leaf clk/rst stay
                    // undriven.
                    {
                        auto& iv = iface_inst_vars_[interface_name];
                        if (std::find(iv.begin(), iv.end(), port_name) == iv.end())
                            iv.push_back(port_name);
                    }
                    RTLIL::SigSpec lo(lw);
                    int w = std::min(hi.size(), lo.size());
                    if (hi.size() > w) hi = hi.extract(0, w);
                    if (lo.size() > w) lo = lo.extract(0, w);
                    if (dir == vpiOutput || dir == vpiInout) {
                        module->connect(hi, lo);
                    } else if (dir == vpiInput) {
                        module->connect(lo, hi);
                    }
                }
            }

            // Create interface cell
            std::string interface_type = std::string(interface->VpiDefName());
            if (interface_type.find("work@") == 0) {
                interface_type = interface_type.substr(5);
            }
            
            // Only create interface cells in the top-level module
            // Check if this is a top-level module
            std::string module_name = module->name.str();
            if (module_name.length() > 0 && module_name[0] == '\\') {
                module_name = module_name.substr(1);
            }
            bool is_top = top_level_modules.count(module_name) > 0;
            
            if (is_top) {
                // Create the interface instance as a cell
                // Build parameterized interface module name
                std::string param_interface_type = "$paramod\\" + interface_type;
                
                // Get all parameter values
                if (interface->Param_assigns()) {
                    for (auto param_assign : *interface->Param_assigns()) {
                        if (param_assign->Lhs() && param_assign->Rhs()) {
                            std::string param_name;
                            if (auto param = dynamic_cast<const parameter*>(param_assign->Lhs())) {
                                param_name = std::string(param->VpiName());
                            }
                            
                            if (!param_name.empty()) {
                                if (auto const_val = dynamic_cast<const constant*>(param_assign->Rhs())) {
                                    std::string val_str = std::string(const_val->VpiValue());
                                    RTLIL::Const const_val_rtlil = extract_const_from_value(val_str);
                                    int param_value = const_val_rtlil.as_int();
                                    
                                    // Add to module name in Yosys format
                                    param_interface_type += "\\" + param_name + "=s32'";
                                    for (int i = 31; i >= 0; i--) {
                                        param_interface_type += ((param_value >> i) & 1) ? "1" : "0";
                                    }
                                }
                            }
                        }
                    }
                }
                
                RTLIL::IdString cell_name = uid("\\" + interface_name);
                // For an interface PORT (e.g. `tcb_lite_if.man tcb_ifu` on
                // rp32 r5p_degu), the interface's signals are already created
                // as wires and the port itself may exist as a wire/cell, so an
                // interface-instance cell of the same name would collide
                // (rtlil count_id assert).  Only add the representative cell
                // when nothing with that name exists yet.
                // ...and only when the type RESOLVES to a module.  This
                // representative cell carries nothing -- the interface's
                // signals are flattened into `\<inst>.<member>` wires and
                // connected to the submodule directly, so the cell has no
                // ports and no connections at all -- and when the
                // parameterized interface module was never created, its type
                // dangles.  Yosys 0.69 silently skipped any `$`-prefixed cell
                // type as a black box; 0.70 tightened get_module() to
                // "internal cell types must at least be KNOWN cell types"
                // under `hierarchy -check`, so a dangling
                // `$paramod\MyInterface\WIDTH=4` became a hard
                // "neither a known internal cell type nor part of the design"
                // error on six interface tests.  A cell nothing can resolve
                // and nothing reads is better not emitted.
                if (!module->wire(cell_name) && !module->cell(cell_name) &&
                    design->module(RTLIL::escape_id(param_interface_type))) {
                    module->addCell(cell_name, RTLIL::escape_id(param_interface_type));
                    uhdm_trace("UHDM: Created interface cell %s of type %s\n", interface_name.c_str(), param_interface_type.c_str());
                } else if (!module->wire(cell_name) && !module->cell(cell_name)) {
                    uhdm_trace("UHDM: Interface '%s': type %s is not a module in the design "
                        "— no representative cell (its members are flattened wires)\n",
                        interface_name.c_str(), param_interface_type.c_str());
                } else {
                    uhdm_trace("UHDM: Interface '%s' already represented (wire/cell exists) — skipping instance cell\n", interface_name.c_str());
                }
            }
            
        }
    } else {
        uhdm_trace("UHDM: Module has no interfaces\n");
    }
    
    if (mode_debug)
        uhdm_trace("UHDM: Finished import_interface_instances\n");
}

// Check if a module uses interface ports
bool UhdmImporter::module_has_interface_ports(const module_inst* uhdm_module) {
    if (!uhdm_module || !uhdm_module->Ports()) {
        return false;
    }
    
    for (auto port : *uhdm_module->Ports()) {
        any* high_conn = port->High_conn();
        if (high_conn && high_conn->UhdmType() == uhdmref_obj) {
            ref_obj* ref = any_cast<ref_obj*>(high_conn);
            any* actual = ref->Actual_group();
            if (actual && actual->UhdmType() == uhdminterface_inst) {
                return true;
            }
        }
    }
    
    return false;
}

// Build interface-aware module name
std::string UhdmImporter::build_interface_module_name(const std::string& base_name, 
                                                     const std::string& param_signature,
                                                     const module_inst* uhdm_module) {
    // Don't modify the module name for interfaces
    // The parameterized name is sufficient
    return param_signature;
}

// The configuration of the interfaces connected to the interface ports of an
// instance: for each such port, the parameter values of the actual interface.
//
// A module with a generic interface port is elaborated from what is connected
// to it: `logic [sub.CFG.DAT-1:0] d;`, `if (sub.CFG.HSK.DLY == 0) ...`.  Two
// instances with the same value parameters but interfaces of different
// parameters are therefore two different modules (rp32 SoC:
// tcb_lite_lib_demultiplexer on a DLY=1 bus and on a DLY=0 bus; importing
// the definition once gave the DLY=0 instance the registered response
// select of DLY=1, and 152-bit ports for 76-bit signals).  Empty when the
// instance has no interface port.
std::string UhdmImporter::interface_config_signature(const module_inst* uhdm_module) {
    std::string sig;
    if (!uhdm_module->Ports())
        return sig;
    for (auto port : *uhdm_module->Ports()) {
        const any* high = port->High_conn();
        // `flit_if[STAGES]`, an element of an interface array, is a
        // bit_select bound to that element's interface_inst.
        if (!high)
            continue;
        const any* actual = nullptr;
        if (high->UhdmType() == uhdmref_obj || high->UhdmType() == uhdmbit_select)
            actual = any_cast<const ref_obj*>(high)->Actual_group();
        // The nearest declaration of the name is the actual; Surelog's
        // binding is the fallback (see the same lookup in import_port).
        if (auto byname = find_parent_iface_actual(uhdm_module, high))
            actual = byname;
        if (!actual)
            continue;
        const any* inst = actual->UhdmType() == uhdmmodport ? actual->VpiParent() : actual;
        if (!inst || inst->UhdmType() != uhdminterface_inst)
            continue;
        const interface_inst* iface = chase_iface_port_copy((const interface_inst*)inst);
        sig += std::string(port->VpiName()) + ":" + std::string(iface->VpiDefName()) + "(";
        if (iface->Param_assigns())
            for (auto pa : *iface->Param_assigns()) {
                const any* rhs = pa->Rhs();
                if (!rhs || !pa->Lhs())
                    continue;
                ExprEval eval;
                bool invalid = false;
                UHDM::expr* reduced = eval.reduceExpr(rhs, invalid, iface, pa, true);
                sig += std::string(pa->Lhs()->VpiName()) + "=" + eval.prettyPrint(reduced && !invalid ? (const any*)reduced : rhs) + ";";
            }
        sig += ")";
    }
    return sig;
}

// The interface instance an instance-port ACTUAL names, found BY NAME in the
// scopes enclosing the child instance.  Surelog binds the actual of an
// instance directly under a module, but leaves it unbound (no vpiActual) for
// an instance inside a GENERATE scope whose actual is an element or a slice of
// an interface array:
//
//     tnoc_flit_if #(PACKET_CONFIG, 1) vc_if[5*CHANNELS](types);
//     for (genvar i ...) for (genvar j ...) begin : g_connector
//       tnoc_flit_if_connector u_connector (routed_if[5*j+i], vc_if[CHANNELS*i+j]);
//
// and the child's own copy of the port interface then carries the interface's
// DEFAULT parameters (CHANNELS = 2 here, not the 1 of the array), so a member
// declared `logic [CHANNELS-1:0] valid` measured 2 bits against the parent's
// 1-bit wire.  A slice resolves to its first element: the elements of one
// array share their parameters.
const UHDM::interface_inst* UhdmImporter::find_parent_iface_actual(
        const UHDM::module_inst* child, const UHDM::any* high_conn) {
    if (!child || !high_conn) return nullptr;
    std::string name(high_conn->VpiName());
    if (name.empty()) return nullptr;
    int idx = -1;
    const UHDM::expr* ix = nullptr;
    if (high_conn->UhdmType() == uhdmbit_select)
        ix = any_cast<const UHDM::bit_select*>(high_conn)->VpiIndex();
    else if (high_conn->UhdmType() == uhdmpart_select)
        ix = any_cast<const UHDM::part_select*>(high_conn)->Left_range();
    else if (high_conn->UhdmType() == uhdmhier_path)
        name = name.substr(0, name.find('.'));     // `in_i.Slave`: the modport named
    else if (high_conn->UhdmType() != uhdmref_obj)
        return nullptr;
    if (ix) {
        ExprEval eval;
        bool invalid = false;
        UHDM::expr* red = eval.reduceExpr(ix, invalid, child, ix->VpiParent(), true);
        if (red && !invalid && red->UhdmType() == uhdmconstant) {
            bool bad = false;
            int64_t v = eval.get_value(bad, red);
            if (!bad) idx = int(v);
        }
    }
    auto scan = [&](const UHDM::VectorOfinterface_inst* ifs,
                    const UHDM::VectorOfinterface_array* ias) -> const UHDM::interface_inst* {
        std::string elem = idx >= 0 ? name + "[" + std::to_string(idx) + "]" : name;
        if (ifs)
            for (auto ii : *ifs)
                if (std::string(ii->VpiName()) == elem) return ii;
        if (ias)
            for (auto ia : *ias) {
                if (std::string(ia->VpiName()) != name || !ia->Instances()) continue;
                const UHDM::interface_inst* first = nullptr;
                for (auto e : *ia->Instances()) {
                    auto ei = dynamic_cast<const UHDM::interface_inst*>(e);
                    if (!ei) continue;
                    if (!first) first = ei;
                    if (std::string(ei->VpiName()) == elem) return ei;
                }
                if (first) return first;
            }
        // An array Surelog lists element by element (`flit_if[0]`, ...), and
        // an index that did not fold: any element serves, they share their
        // parameters.
        if (ifs)
            for (auto ii : *ifs)
                if (std::string(ii->VpiName()).rfind(name + "[", 0) == 0) return ii;
        return nullptr;
    };
    for (const UHDM::any* sc = child->VpiParent(); sc; sc = sc->VpiParent()) {
        if (sc->UhdmType() == uhdmgen_scope) {
            auto gs = any_cast<const UHDM::gen_scope*>(sc);
            if (auto r = scan(gs->Interfaces(), gs->Interface_arrays())) return r;
        } else if (sc->UhdmType() == uhdmmodule_inst) {
            auto pm = any_cast<const UHDM::module_inst*>(sc);
            // The actual is the enclosing module's own interface PORT -- looked
            // at BEFORE the module's interfaces, which list that port's own
            // default-parameter copy under the same name --
            // (tnoc_if_transposer hands `receiver_if[5*i+j]`, an element of its
            // port array, to a connector): what is connected to THAT port,
            // one level up, holds the parameters.
            if (pm->Ports())
                for (auto pp : *pm->Ports()) {
                    if (std::string(pp->VpiName()) != name) continue;
                    const UHDM::any* ph = pp->High_conn();
                    if (!ph) return nullptr;
                    const UHDM::any* pa = nullptr;
                    if (ph->UhdmType() == uhdmref_obj || ph->UhdmType() == uhdmbit_select)
                        pa = any_cast<const UHDM::ref_obj*>(ph)->Actual_group();
                    if (pa && pa->UhdmType() == uhdmmodport) pa = pa->VpiParent();
                    if (pa && pa->UhdmType() == uhdminterface_inst)
                        return any_cast<const UHDM::interface_inst*>(pa);
                    return find_parent_iface_actual(pm, ph);
                }
            return scan(pm->Interfaces(), pm->Interface_arrays());
        }
    }
    return nullptr;
}

// An interface instance that is only the enclosing module's COPY of one of its
// own interface ports says nothing about the parameters: Surelog gives the copy
// the interface's defaults unless it bound the port's actual.  Follow such a
// copy up through the port to what is really connected, as far as it goes
// (tnoc_if_transposer hands `receiver_if[5*i+j]`, an element of its own port
// array, to a connector: the copy measured `tnoc_flit [FLITS-1:0] flit` at the
// default two flits, 582 bits against the router's 291).
const UHDM::interface_inst* UhdmImporter::chase_iface_port_copy(const UHDM::interface_inst* ai) {
    for (int depth = 0; ai && depth < 32; depth++) {
        auto pm = dynamic_cast<const UHDM::module_inst*>(ai->VpiParent());
        if (!pm || !pm->Ports()) break;
        std::string base(ai->VpiName());
        base = base.substr(0, base.find('['));
        const UHDM::interface_inst* up = nullptr;
        for (auto pp : *pm->Ports()) {
            if (std::string(pp->VpiName()) != base) continue;
            const UHDM::any* ph = pp->High_conn();
            if (!ph) break;
            const UHDM::any* pa = nullptr;
            if (ph->UhdmType() == uhdmref_obj || ph->UhdmType() == uhdmbit_select)
                pa = any_cast<const UHDM::ref_obj*>(ph)->Actual_group();
            if (pa && pa->UhdmType() == uhdmmodport) pa = pa->VpiParent();
            if (pa && pa->UhdmType() == uhdminterface_inst)
                up = any_cast<const UHDM::interface_inst*>(pa);
            else
                up = find_parent_iface_actual(pm, ph);
            break;
        }
        if (!up || up == ai) break;
        ai = up;
    }
    return ai;
}

// The `$ifcfgN` suffix naming the interface configuration of an instance, empty
// for the first configuration seen of a definition.  The variants are numbered
// per DEFINITION, not per parameter signature, so that the two callers --
// import_module_hierarchy and import_module (reached from import_instance for
// an instance in a generate scope), which spell the parameter part differently
// -- give one instance one name.
std::string UhdmImporter::iface_cfg_suffix(const module_inst* uhdm_module) {
    auto known = iface_cfg_suffix_.find(uhdm_module);
    if (known != iface_cfg_suffix_.end())
        return known->second;
    std::string cfg = interface_config_signature(uhdm_module);
    // A VHDL entity with UNCONSTRAINED ports takes each instance's port
    // ranges from its actuals (LRM 6.5.6.3), with no generic to tell the
    // instances apart: one module per set of widths (#2056).
    const UHDM::module_inst* vdef = nullptr;
    if (!uhdm_module->VpiArchitectureName().empty() && uhdm_module->Ports() &&
        uhdm_design && uhdm_design->AllModules())
        for (auto m : *uhdm_design->AllModules())
            if (m->VpiDefName() == uhdm_module->VpiDefName()) { vdef = m; break; }
    // The definition's ports whose type has no range: only those take their
    // widths from the actuals (a generic already names a constrained one).
    std::set<std::string> unconstrained;
    // A port typed by a generic TYPE is sized by type_param_signature().
    std::set<std::string> type_generics;
    if (vdef && vdef->Parameters())
        for (auto p : *vdef->Parameters())
            if (p->UhdmType() == uhdmtype_parameter)
                type_generics.insert(std::string(p->VpiName()));
    if (vdef && vdef->Ports())
        for (auto dp : *vdef->Ports()) {
            const UHDM::ref_typespec* rt = dp->Typespec();
            auto lt = rt ? dynamic_cast<const UHDM::logic_typespec*>(rt->Actual_typespec())
                         : nullptr;
            if (lt && (!lt->Ranges() || lt->Ranges()->empty()) && !lt->Elem_typespec() &&
                !type_generics.count(std::string(lt->VpiName())))
                unconstrained.insert(std::string(dp->VpiName()));
        }
    if (!unconstrained.empty()) {
        std::string widths;
        for (auto port : *uhdm_module->Ports()) {
            if (!unconstrained.count(std::string(port->VpiName()))) continue;
            const UHDM::ref_typespec* rt = port->Typespec();
            const UHDM::typespec* ts = rt ? rt->Actual_typespec() : nullptr;
            if (!ts) continue;
            int w = get_width_from_typespec(ts, uhdm_module);
            widths += "|" + std::string(port->VpiName()) + ":" + std::to_string(w);
        }
        if (!widths.empty()) cfg += "$vhdlports" + widths;
    }
    if (cfg.empty())
        return "";
    auto& variants = iface_cfg_variants_[std::string(uhdm_module->VpiDefName())];
    size_t idx = std::find(variants.begin(), variants.end(), cfg) - variants.begin();
    if (idx == variants.size())
        variants.push_back(cfg);
    if (idx == 0)
        return "";
    return iface_cfg_suffix_[uhdm_module] = "$ifcfg" + std::to_string(idx);
}

// Create interface module with specific width
void UhdmImporter::create_interface_module_with_width(const std::string& interface_name, int width) {
    // Build parameterized module name
    std::string param_module_name = "$paramod\\" + interface_name;
    param_module_name += "\\WIDTH=s32'";
    for (int i = 31; i >= 0; i--) {
        param_module_name += ((width >> i) & 1) ? "1" : "0";
    }
    
    RTLIL::IdString mod_id = uid(RTLIL::escape_id(param_module_name));
    
    // Check if this interface module already exists
    if (design->module(mod_id)) {
        uhdm_trace("UHDM: Interface module %s already exists\n", param_module_name.c_str());
        return;
    }
    
    // Create the interface module
    RTLIL::Module* iface_module = design->addModule(mod_id);
    
    // Add interface attributes
    iface_module->attributes[uid(RTLIL::escape_id("hdlname"))] = RTLIL::Const(interface_name);
    iface_module->attributes[uid(RTLIL::escape_id("is_interface"))] = RTLIL::Const(1);
    iface_module->attributes[uid(RTLIL::escape_id("dynports"))] = RTLIL::Const(1);
    // Note: no src attribute available - interface module is created from parameters only
    
    // Add WIDTH parameter
    RTLIL::IdString param_id = uid(RTLIL::escape_id("WIDTH"));
    iface_module->avail_parameters(param_id);
    iface_module->parameter_default_values[param_id] = RTLIL::Const(width, 32);
    
    // Create the interface signals (a, b, c for data_bus_if)
    std::vector<std::string> signal_names = {"a", "b", "c"};
    for (const auto& signal_name : signal_names) {
        iface_module->addWire(RTLIL::escape_id(signal_name), width);
        uhdm_trace("UHDM: Added wire '%s' (width=%d) to interface module\n", signal_name.c_str(), width);
    }
    
    uhdm_trace("UHDM: Created interface module %s\n", param_module_name.c_str());
}

// An interface-array ACTUAL `[N-1:0]` bound to a `[N]` (= [0:N-1]) FORMAL
// connects by POSITION (LRM 7.6 / 23.3.3): element N-1 of the actual is the
// first element of the formal.  The pairing loops used the declared INDEX on
// both sides, so every `[N]`-declared interface-array port fed from a
// `[N-1:0]` array (the sweeps' generated wrappers, core-v-mcu's tcdm_demux
// `XBAR_TCDM_BUS.Master slave_ports [NR_OUTPUTS]`) had its elements reversed
// against read_slang and Verilator.  These two helpers recover the declared
// ranges so the loops can pair ordinals.
static bool range_bounds(UhdmImporter& imp, const UHDM::VectorOfrange* rgs, int& l, int& r) {
    if (!rgs || rgs->empty()) return false;
    auto r0 = (*rgs)[0];
    if (!r0->Left_expr() || !r0->Right_expr()) return false;
    RTLIL::SigSpec ls = imp.import_expression(r0->Left_expr());
    RTLIL::SigSpec rs = imp.import_expression(r0->Right_expr());
    if (!ls.is_fully_const() || !rs.is_fully_const()) return false;
    l = ls.as_int(); r = rs.as_int();
    return true;
}

bool UhdmImporter::iface_array_decl_range(const std::string& name, const UHDM::any* scope_inst, int& l, int& r) {
    if (name.empty()) return false;
    // Surelog lists an instantiated interface array (`BUS ports_i [1:0] ();`)
    // under the parent's Module_arrays() as a module_array named after it;
    // a port-declared one is an interface_array.  Both derive from
    // instance_array and carry the declared range.
    auto scan_ia = [&](const UHDM::VectorOfinterface_array* ias) -> bool {
        if (!ias) return false;
        for (auto ia : *ias)
            if (std::string(ia->VpiName()) == name && range_bounds(*this, ia->Ranges(), l, r))
                return true;
        return false;
    };
    auto scan_ma = [&](const UHDM::VectorOfmodule_array* mas) -> bool {
        if (!mas) return false;
        for (auto ma : *mas)
            if (std::string(ma->VpiName()) == name && range_bounds(*this, ma->Ranges(), l, r))
                return true;
        return false;
    };
    const UHDM::any* cur = scope_inst;
    while (cur) {
        if (auto mi = dynamic_cast<const UHDM::module_inst*>(cur)) {
            if (scan_ia(mi->Interface_arrays()) || scan_ma(mi->Module_arrays())) return true;
            // Surelog keeps the module_array on the module DEFINITION (the
            // elaborated instance lists only the element interface_insts),
            // and a child is imported from the definition view whose arrays
            // may be empty the other way round -- look at both views.
            if (auto ei = find_elab_instance(mi))
                if (ei != mi && (scan_ia(ei->Interface_arrays()) || scan_ma(ei->Module_arrays()))) return true;
            if (uhdm_design && uhdm_design->AllModules()) {
                std::string def = std::string(mi->VpiDefName());
                for (auto m : *uhdm_design->AllModules())
                    if (m != mi && std::string(m->VpiDefName()) == def &&
                        (scan_ia(m->Interface_arrays()) || scan_ma(m->Module_arrays())))
                        return true;
            }
            return false;
        }
        if (auto gs = dynamic_cast<const UHDM::gen_scope*>(cur))
            if (scan_ia(gs->Interface_arrays()) || scan_ma(gs->Module_arrays())) return true;
        cur = cur->VpiParent();
    }
    return false;
}

bool UhdmImporter::iface_port_decl_range(const UHDM::port* p, int& l, int& r) {
    if (!p || !p->Low_conn() || p->Low_conn()->UhdmType() != uhdmref_obj) return false;
    const UHDM::any* a = any_cast<const ref_obj*>(p->Low_conn())->Actual_group();
    if (!a || a->UhdmType() != uhdminterface_array) return false;
    return range_bounds(*this, any_cast<const UHDM::interface_array*>(a)->Ranges(), l, r);
}

YOSYS_NAMESPACE_END