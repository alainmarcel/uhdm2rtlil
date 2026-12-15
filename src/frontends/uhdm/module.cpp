/*
 * Module-specific UHDM to RTLIL translation
 * 
 * This file handles the translation of module-level constructs including
 * ports, nets, and module instantiations.
 */

#include "uhdm2rtlil.h"
#include <uhdm/UhdmListener.h>
#include <uhdm/ref_var.h>
#include <uhdm/vpi_visitor.h>
#include <uhdm/packed_array_var.h>
#include <uhdm/gen_scope.h>
#include <cctype>
#include <functional>
#include <uhdm/gen_scope_array.h>
#include <uhdm/uhdm_types.h>
#include <uhdm/union_typespec.h>
#include <uhdm/packed_array_typespec.h>
#include <uhdm/array_typespec.h>
#include <uhdm/method_func_call.h>
#include <uhdm/method_task_call.h>
#include <uhdm/task_call.h>
#include <uhdm/packed_array_net.h>
#include <uhdm/ExprEval.h>
#include <uhdm/func_call.h>
#include <uhdm/function.h>
#include <uhdm/parameter.h>
#include <uhdm/variables.h>
#include <uhdm/logic_typespec.h>
#include <uhdm/integer_typespec.h>
#include <uhdm/int_typespec.h>
#include <uhdm/short_int_typespec.h>
#include <uhdm/long_int_typespec.h>
#include <uhdm/byte_typespec.h>
#include <uhdm/bit_typespec.h>
#include <uhdm/struct_typespec.h>
YOSYS_NAMESPACE_BEGIN

using namespace UHDM;

// Import a module port
void UhdmImporter::import_port(const port* uhdm_port, int positional_idx) {
    std::string portname = std::string(uhdm_port->VpiName());
    int direction = uhdm_port->VpiDirection();

    // Handle empty port names — blackbox modules instantiated with
    // positional args (e.g. `unknown u(~i, w);` in
    // yosys/tests/various/abc9.v) have ports with no VpiName.  Use
    // `$<index>` (Verilog frontend's positional-port convention) so
    // each unnamed port gets a unique wire name and the cell-side
    // connection lookup matches.
    if (portname.empty()) {
        if (positional_idx > 0) {
            portname = "$" + std::to_string(positional_idx);
        } else {
            log_warning("UHDM: Port has empty name, using default name 'unnamed_port'\n");
            portname = "unnamed_port";
        }
    }
    
    if (mode_debug)
        log("  Importing port: %s (dir=%d)\n", portname.c_str(), direction);
    
    // Get port width
    int width = get_width(uhdm_port, current_instance);
    // A GENERIC interface port (`interface bus`, IEEE 1800-2023 25.3.3) has
    // an unsupported_typespec in the definition and measures 1 bit; it is an
    // interface port when an elaborated instance of this module connects an
    // interface instance (or modport) to it.
    if (width >= 0 && uhdm_port->Typespec() && uhdm_port->Typespec()->Actual_typespec() &&
        uhdm_port->Typespec()->Actual_typespec()->UhdmType() == uhdmunsupported_typespec &&
        current_instance) {
        build_elab_index();
        auto eit = elab_insts_by_def_.find(std::string(current_instance->VpiDefName()));
        if (eit != elab_insts_by_def_.end())
            for (auto ei : eit->second) {
                if (!ei->Ports()) continue;
                for (auto ep : *ei->Ports()) {
                    if (std::string(ep->VpiName()) != portname) continue;
                    auto elc = ep->Low_conn();
                    const UHDM::any* ea = (elc && elc->UhdmType() == uhdmref_obj)
                        ? any_cast<const ref_obj*>(elc)->Actual_group() : nullptr;
                    if (ea && (ea->UhdmType() == uhdminterface_inst || ea->UhdmType() == uhdmmodport))
                        width = -1;
                    break;
                }
                if (width < 0) break;
            }
    }
    
    // Check if this is an interface port.  get_width returns -1 for a single
    // interface port and a more-negative value for an ARRAY of interface ports
    // (e.g. -2 for `myif.man m [2-1:0]`); both must create a 1-bit placeholder,
    // never a negative-width wire.  The per-element signals (m[0].vld, ...) are
    // created separately, so the placeholder only holds the port-list slot.
    if (width < 0) {
        uhdm_trace("UHDM: Port '%s' is an interface type, creating placeholder\n", portname.c_str());
        // For interface ports, create a special wire that won't be used for connections
        // but serves as a placeholder for the port list
        RTLIL::Wire* w = module->addWire(RTLIL::escape_id(portname), 1);
        
        // Add interface-specific attributes
        w->attributes[uid(RTLIL::escape_id("is_interface"))] = RTLIL::Const(1);
        
        // Get the interface type information from the port's typespec
        if (uhdm_port->Typespec()) {
            const UHDM::ref_typespec* ref_typespec = uhdm_port->Typespec();
            const UHDM::typespec* typespec = nullptr;
            
            // Get actual typespec from ref_typespec
            if (ref_typespec && ref_typespec->Actual_typespec()) {
                typespec = ref_typespec->Actual_typespec();
            }
            // An ARRAY of interface ports (`myif.man m [N]`) carries an
            // array_typespec wrapping the per-element interface (modport)
            // typespec.  Unwrap it so the interface handling below runs; the
            // array dimension is taken from the port width (-N) further down.
            if (typespec && typespec->UhdmType() == uhdmarray_typespec) {
                auto at = any_cast<const UHDM::array_typespec*>(typespec);
                if (at->Elem_typespec() && at->Elem_typespec()->Actual_typespec())
                    typespec = at->Elem_typespec()->Actual_typespec();
            }

            // An interface-ARRAY port whose array_typespec is BARE (no
            // Elem_typespec -- tnoc's `tnoc_flit_if.sender sender_if[CHANNELS]`
            // at the top level, and any `bus_if.sender s[N]` whose N is a
            // struct-parameter field): the unwrap above finds nothing, this
            // branch was skipped, and the port got NO member wires of its own.
            // Only the element instances Surelog happened to materialise were
            // imported later (one, or none at all for tnoc: the hierarchy then
            // died on "does not have a port named 'sender_if.vc_ready'", seven
            // tnoc rows read-failed).  The Low_conn's interface_array names
            // the interface and modport ("tnoc_flit_if.sender"); take them
            // from there and let the branch run.
            std::string ia_type, ia_modport;
            {
                // the interface / modport named by a port's Low_conn actual
                auto from_actual = [&](const UHDM::any* a) {
                    if (!a) return;
                    std::string dn;
                    if (a->UhdmType() == uhdmmodport) {
                        auto mpo = any_cast<const UHDM::modport*>(a);
                        if (ia_modport.empty()) ia_modport = std::string(mpo->VpiName());
                        if (mpo->VpiParent()) dn = std::string(mpo->VpiParent()->VpiDefName());
                    } else if (a->UhdmType() == uhdminterface_inst) {
                        dn = std::string(any_cast<const UHDM::interface_inst*>(a)->VpiDefName());
                    }
                    if (dn.find("work@") == 0) dn = dn.substr(5);
                    if (ia_type.empty()) ia_type = dn;
                };
                const UHDM::any* lc = uhdm_port->Low_conn();
                const UHDM::any* a = (lc && lc->UhdmType() == uhdmref_obj)
                    ? any_cast<const ref_obj*>(lc)->Actual_group() : nullptr;
                from_actual(a);
                // An ELABORATED interface-array port's actual is the
                // interface_array itself, which names nothing; the module
                // DEFINITION's port of the same name binds to the modport.
                if (ia_type.empty() && a && a->UhdmType() == uhdminterface_array &&
                    uhdm_design && uhdm_design->AllModules() && current_instance) {
                    std::string def = std::string(current_instance->VpiDefName());
                    for (auto m : *uhdm_design->AllModules()) {
                        if (std::string(m->VpiDefName()) != def || !m->Ports()) continue;
                        for (auto dp : *m->Ports()) {
                            if (std::string(dp->VpiName()) != portname) continue;
                            auto lc2 = dp->Low_conn();
                            if (lc2 && lc2->UhdmType() == uhdmref_obj)
                                from_actual(any_cast<const ref_obj*>(lc2)->Actual_group());
                            break;
                        }
                        if (!ia_type.empty()) break;
                    }
                }
                // A GENERIC interface port, `module consumer(interface bus)`
                // (IEEE 1800-2023 25.3.3): the definition does not say which
                // interface it takes -- Surelog types it unsupported_typespec
                // and binds a fabricated net -- so the port got no member
                // wires and the parent's `bus.data` connection hit "does not
                // have a port named 'bus.data'".  The interface is the one an
                // elaborated instance of this module connects; take it from
                // that instance's port.
                if (ia_type.empty() && typespec &&
                    typespec->UhdmType() == uhdmunsupported_typespec && current_instance) {
                    build_elab_index();
                    auto eit = elab_insts_by_def_.find(std::string(current_instance->VpiDefName()));
                    if (eit != elab_insts_by_def_.end()) {
                        for (auto ei : eit->second) {
                            if (!ei->Ports()) continue;
                            for (auto ep : *ei->Ports()) {
                                if (std::string(ep->VpiName()) != portname) continue;
                                auto elc = ep->Low_conn();
                                if (elc && elc->UhdmType() == uhdmref_obj)
                                    from_actual(any_cast<const ref_obj*>(elc)->Actual_group());
                                break;
                            }
                            if (!ia_type.empty()) break;
                        }
                    }
                }
                if (!ia_type.empty())
                    uhdm_trace("UHDM: interface port '%s' typed from its low_conn: %s / %s\n",
                        portname.c_str(), ia_type.c_str(), ia_modport.c_str());
            }
            // Get interface type name
            if ((typespec && typespec->UhdmType() == uhdminterface_typespec) || !ia_type.empty()) {
                const UHDM::interface_typespec* iface_ts =
                    (typespec && typespec->UhdmType() == uhdminterface_typespec)
                        ? any_cast<const UHDM::interface_typespec*>(typespec) : nullptr;
                std::string interface_type = ia_type;
                std::string modport_name = ia_modport;
                
                // Check if this is a modport (has vpiIsModPort)
                if (iface_ts && iface_ts->VpiIsModPort()) {
                    // This is a modport, so get the modport name
                    modport_name = std::string(iface_ts->VpiName());
                    
                    // The parent should be the actual interface typespec
                    if (iface_ts->VpiParent() && iface_ts->VpiParent()->UhdmType() == uhdminterface_typespec) {
                        const UHDM::interface_typespec* parent_iface_ts = 
                            any_cast<const UHDM::interface_typespec*>(iface_ts->VpiParent());
                        interface_type = std::string(parent_iface_ts->VpiName());
                    } 
                } else if (iface_ts) {
                    // This is the interface itself
                    interface_type = std::string(iface_ts->VpiName());
                }

                if (interface_type.empty())
                {
                    const UHDM::any *lowconn = uhdm_port->Low_conn();
                    if (lowconn && lowconn->UhdmType() == uhdmref_obj)
                    {
                        const ref_obj *ref = (const ref_obj *)lowconn;
                        const any *actual = ref->Actual_group();
                        if (actual && actual->UhdmType() == uhdmmodport)
                        {
                            modport *mod = (modport *)actual;
                            const any *inst = mod->VpiParent();
                            interface_type = std::string(inst->VpiDefName());
                        }
                    }
                }

                // If we still don't have interface type, try other sources
                if (interface_type.empty()) {
                    if (ref_typespec && !ref_typespec->VpiDefName().empty()) {
                        interface_type = std::string(ref_typespec->VpiDefName());
                    } else if (iface_ts && !iface_ts->VpiDefName().empty()) {
                        interface_type = std::string(iface_ts->VpiDefName());
                    }
                }
                
                if (!interface_type.empty()) {
                    // Remove work@ prefix if present
                    if (interface_type.find("work@") == 0) {
                        interface_type = interface_type.substr(5);
                    }
                    
                    // Check if we need to use a parameterized interface name
                    std::string final_interface_type = interface_type;
                    
                    // Try to determine the WIDTH parameter from the context
                    // First check if the parent module has a WIDTH parameter
                    if (module->parameter_default_values.count(uid(RTLIL::escape_id("WIDTH")))) {
                        // Build the parameterized interface name
                        std::string param_interface_name = RTLIL::escape_id("$paramod") + RTLIL::escape_id(interface_type);
                        param_interface_name +=  RTLIL::escape_id("WIDTH=");
                        RTLIL::Const width_val = module->parameter_default_values.at(uid(RTLIL::escape_id("WIDTH")));
                        //if (width_val.flags & RTLIL::CONST_FLAG_SIGNED) {
                            param_interface_name += "s";
                        //}
                        param_interface_name += std::to_string(width_val.size()) + "'";
                        // Add binary representation
                        for (int i = width_val.size() - 1; i >= 0; i--) {
                            param_interface_name += (width_val[i] == RTLIL::State::S1) ? "1" : "0";
                        }
                        
                        // Check if this parameterized interface module exists
                        //if (design->module(RTLIL::escape_id(param_interface_name))) {
                            final_interface_type = param_interface_name;
                            uhdm_trace("UHDM: Using parameterized interface name: %s\n", final_interface_type.c_str());
                        //}
                    }
                    
                    w->attributes[uid(RTLIL::escape_id("interface_type"))] = RTLIL::Const( final_interface_type);
                }
                
                // Set modport name
                if (!modport_name.empty()) {
                    w->attributes[uid(RTLIL::escape_id("interface_modport"))] = RTLIL::Const(modport_name);
                }

                // Create the per-signal wires inside this module (e.g.
                // `\bus.in`, `\bus.out`) for an interface modport port.
                // Without these, hier_path references inside the body
                // (`assign bus.out = bus.in;`) can't resolve, and the
                // later interface-port-expansion pass has nothing to
                // promote to ports.  Source the signals from the
                // modport's IODecls when possible (so direction matches
                // the modport view); fall back to the parent interface's
                // nets.
                const UHDM::modport* mp = nullptr;
                const UHDM::interface_inst* iface_inst = nullptr;
                if (auto lowconn = uhdm_port->Low_conn()) {
                    if (lowconn->UhdmType() == uhdmref_obj) {
                        auto ref = any_cast<const ref_obj*>(lowconn);
                        if (auto actual = ref->Actual_group()) {
                            if (actual->UhdmType() == uhdmmodport)
                                mp = any_cast<const UHDM::modport*>(actual);
                            else if (actual->UhdmType() == uhdminterface_inst)
                                iface_inst = any_cast<const UHDM::interface_inst*>(actual);
                        }
                    }
                }
                if (mp && mp->VpiParent() &&
                    mp->VpiParent()->UhdmType() == uhdminterface_inst)
                    iface_inst = any_cast<const UHDM::interface_inst*>(mp->VpiParent());

                // For an ARRAY of interface ports (`myif.man m [N]`), Surelog's
                // Low_conn does not resolve to the modport / interface_inst the
                // way a single interface port does.  Fall back to locating any
                // elaborated instance of this interface type in the design (for
                // field widths) and its named modport (for field directions), so
                // the per-element field ports below can still be created.
                auto has_signals = [](const UHDM::interface_inst* ii) {
                    return ii && ((ii->Nets() && !ii->Nets()->empty()) ||
                                  (ii->Variables() && !ii->Variables()->empty()));
                };
                if ((!mp || !has_signals(iface_inst)) && !interface_type.empty() &&
                    uhdm_design && uhdm_design->AllInterfaces()) {
                    for (auto ii : *uhdm_design->AllInterfaces()) {
                        std::string dn = std::string(ii->VpiDefName());
                        if (dn.find("work@") == 0) dn = dn.substr(5);
                        if (dn != interface_type) continue;
                        // Prefer an instance that actually carries its signals
                        // (so per-field WIDTHS resolve — a stub from Low_conn /
                        // mp->VpiParent has none, which sized struct buses to 1).
                        if (!iface_inst || (!has_signals(iface_inst) && has_signals(ii)))
                            iface_inst = ii;
                        if (!mp && !modport_name.empty() && ii->Modports())
                            for (auto m : *ii->Modports())
                                if (std::string(m->VpiName()) == modport_name) { mp = m; break; }
                    }
                }

                // AllModules has the unelaborated interface_inst (default
                // parameter values).  Swap in the elaborated form's port
                // iface_inst so per-signal widths reflect the parent's
                // `#(.W(N))` override.  Without this, a `bus` port whose
                // declared field is `logic [W-1:0] data` always materialises
                // as the default `W` width, even when the parent
                // instantiated the interface with a wider `W`.
                if (uhdm_design && uhdm_design->TopModules() && current_instance) {
                    std::string def = std::string(current_instance->VpiDefName());
                    std::function<const UHDM::module_inst*(const UHDM::module_inst*)> find =
                        [&](const UHDM::module_inst* m) -> const UHDM::module_inst* {
                        if (!m) return nullptr;
                        if (std::string(m->VpiDefName()) == def &&
                            m != current_instance && m->Ports())
                            return m;
                        if (m->Modules())
                            for (auto c : *m->Modules())
                                if (auto r = find(c)) return r;
                        return nullptr;
                    };
                    // Extract the parent-side interface_inst from a module
                    // instance's port High_conn (carries the overridden
                    // parameter).  Low_conn is the submodule's local view (no
                    // override), so it's not used.  Only `iface_inst` is swapped
                    // (parameter resolution / per-signal widths); `mp` (port
                    // direction) intentionally keeps the submodule's own modport.
                    auto eii_from = [&](const UHDM::module_inst* mi)
                            -> const UHDM::interface_inst* {
                        if (!mi || !mi->Ports()) return nullptr;
                        for (auto ep : *mi->Ports()) {
                            if (std::string(ep->VpiName()) != portname) continue;
                            auto hc = ep->High_conn();
                            // High_conn is a `ref_obj` for a plain interface port
                            // (`.sub(bus)`), but a `bit_select` for an interface-
                            // ARRAY element connection (`.sub(intf[0])`).  Both
                            // carry the connected interface instance in their
                            // Actual_group — for the array element this is the
                            // specific element (`top.intf[0]`), which uniquely
                            // holds THIS element's parameter values (the array's
                            // `#(CFG)` override), unlike the signal-/value-less
                            // stub the fallbacks pick.  rp32 SoC `.sub(tcb_dmx[0])`.
                            const UHDM::any* ag = nullptr;
                            if (hc && hc->UhdmType() == uhdmref_obj)
                                ag = any_cast<const ref_obj*>(hc)->Actual_group();
                            else if (hc && hc->UhdmType() == uhdmbit_select)
                                ag = any_cast<const UHDM::bit_select*>(hc)->Actual_group();
                            else if (hc && hc->UhdmType() == uhdmhier_path) {
                                // `.in(in_i.Slave)` -- naming the MODPORT
                                // explicitly, which is what a generated
                                // interface wrapper writes and what any RTL
                                // that connects a specific modport writes --
                                // arrives as a hier_path, and neither of its
                                // path elements carries a vpiActual.  Resolve
                                // the head (`in_i`) by name among the PARENT
                                // instance's interfaces: that is the
                                // elaborated instance holding the real
                                // parameter values.
                                std::string hn = std::string(hc->VpiName());
                                std::string base = hn.substr(0, hn.find('.'));
                                const UHDM::any* par = mi->VpiParent();
                                if (!base.empty() && par &&
                                    par->UhdmType() == uhdmmodule_inst) {
                                    auto pm = any_cast<const UHDM::module_inst*>(par);
                                    if (pm->Interfaces())
                                        for (auto ii : *pm->Interfaces())
                                            if (std::string(ii->VpiName()) == base) {
                                                ag = ii; break;
                                            }
                                }
                            }
                            // The NEAREST declaration of the actual's name
                            // is the actual (LRM 23.9), and Surelog's binding
                            // does not always honour that:
                            //  * unbound, for an element or slice of an
                            //    interface array inside a generate scope;
                            //  * bound to the CHILD's own port copy when the
                            //    actual is named like one of the child's ports
                            //    (`u_connector (receiver_if_xp, receiver_if)`);
                            //  * bound to a same-named interface further OUT
                            //    when the name is the enclosing module's own
                            //    port array (tnoc_route_selector hands
                            //    `receiver_if[i]` to u_demux, and the binding
                            //    lands on tnoc_input_block's `receiver_if`).
                            // So resolve by name first and keep the binding as
                            // the fallback.
                            if (auto byname = find_parent_iface_actual(mi, hc))
                                ag = byname;
                            if (ag) {
                                if (ag->UhdmType() == uhdminterface_inst)
                                    return chase_iface_port_copy(any_cast<const UHDM::interface_inst*>(ag));
                                if (ag->UhdmType() == uhdmmodport) {
                                    auto emp = any_cast<const UHDM::modport*>(ag);
                                    if (emp && emp->VpiParent() &&
                                        emp->VpiParent()->UhdmType() == uhdminterface_inst)
                                        return chase_iface_port_copy(any_cast<const UHDM::interface_inst*>(emp->VpiParent()));
                                }
                            }
                            break;
                        }
                        return nullptr;
                    };
                    // Prefer current_instance's OWN elaborated port — it carries
                    // THIS instance's parameter override (e.g. inst3 with
                    // WIDTH=16).  Matching another same-def instance by name
                    // (find) returns the first one (inst1, WIDTH=8) and gets the
                    // wrong width; only use it when current_instance isn't
                    // elaborated (the AllModules definition pass).
                    const UHDM::interface_inst* eii = eii_from(current_instance);
                    if (!eii) {
                        const UHDM::module_inst* elab = nullptr;
                        // The definition is imported under the PLAIN name,
                        // which is the name of the instances in the first
                        // interface configuration (iface_cfg_suffix): size the
                        // ports from one of those.  Any instance of the
                        // definition used to serve, found by a walk that also
                        // skipped generate scopes -- so a connector used at
                        // CHANNELS = 2 directly under a module sized the ports
                        // of the CHANNELS = 1 instances inside generate loops
                        // (tnoc_route_selector's g_connector).
                        build_elab_index();
                        auto eit = elab_insts_by_def_.find(def);
                        if (eit != elab_insts_by_def_.end())
                            for (auto ei : eit->second)
                                if (ei != current_instance && ei->Ports() &&
                                    iface_cfg_suffix(ei).empty()) { elab = ei; break; }
                        if (!elab)
                            for (auto t : *uhdm_design->TopModules())
                                if (auto r = find(t)) { elab = r; break; }
                        eii = eii_from(elab);
                    }
                    // Don't swap a signal-carrying iface_inst for a signal-less
                    // stub: for an ARRAY interface port the elaborated High_conn
                    // is the whole array, whose representative interface_inst has
                    // no per-element signal nets (which sized struct buses to 1).
                    if (eii && (has_signals(eii) || !has_signals(iface_inst)))
                        iface_inst = eii;
                }

                // When the interface signal's typespec refers to an
                // interface parameter (e.g. `logic [DATA_WIDTH-1:0]`
                // where DATA_WIDTH is on `bus_if`), `get_width` needs
                // the interface_inst as its scope context so ExprEval
                // can resolve the parameter.  Pass `iface_inst` rather
                // than `current_instance` (the module being imported).
                // A bound of an interface signal (`req_t req_dly [0:CFG.HSK.DLY]`)
                // is an expression of the INTERFACE's parameters: it must be
                // evaluated in the connected interface instance, not in the
                // module being imported, where a bare `CFG` resolves to
                // another interface of the module or to the default value
                // (rp32 SoC: the DLY=0 peripheral bus got the 2-element
                // delay line of the default DLY=1 in tcb_lite_dev_gpio/uart
                // and on the `man` side of tcb_lite_lib_register_request).
                auto iface_bound = [&](const UHDM::expr* bound, int& value) -> bool {
                    if (!bound) return false;
                    if (iface_inst) {
                        ExprEval eval;
                        bool invalid = false;
                        UHDM::expr* reduced = eval.reduceExpr(bound, invalid, iface_inst, bound->VpiParent(), true);
                        if (reduced && !invalid && reduced->UhdmType() == uhdmconstant) {
                            bool bad = false;
                            int64_t v = eval.get_value(bad, reduced);
                            if (!bad) { value = int(v); return true; }
                        }
                    }
                    RTLIL::SigSpec sig = import_expression(bound);
                    if (!sig.is_fully_const()) return false;
                    value = sig.as_const().as_int();
                    return true;
                };
                // Set when the last compute_signal_width() measured a vector
                // whose bounds all evaluated in the connected instance: a
                // ONE-bit result is then the member's width, not a failure.
                bool width_from_iface_bounds = false;
                auto compute_signal_width = [&](const UHDM::any* obj) -> int {
                    width_from_iface_bounds = false;
                    const UHDM::scope* ctx = iface_inst
                        ? static_cast<const UHDM::scope*>(iface_inst)
                        : static_cast<const UHDM::scope*>(current_instance);
                    // Unpacked-array interface signal (`logic d [0:1]`, like
                    // tcb_lite_if's `trn_dly [0:DLY]`): get_width yields only the
                    // element width for an array_var, so flatten the modport field
                    // to element_count * element_width (matching the interface
                    // instance signal) so `d[i]` accesses connect through.
                    if (obj && obj->UhdmType() == uhdmarray_var) {
                        auto av = any_cast<const UHDM::array_var*>(obj);
                        int n_elem = 1;
                        if (av->Ranges())
                            for (auto r : *av->Ranges()) {
                                int l = 0, rr = 0;
                                iface_bound(r->Left_expr(), l);
                                iface_bound(r->Right_expr(), rr);
                                n_elem *= std::abs(l - rr) + 1;
                            }
                        int elem_w = 1;
                        if (av->Variables() && !av->Variables()->empty()) {
                            int ew = get_width(const_cast<UHDM::any*>(
                                static_cast<const UHDM::any*>(av->Variables()->at(0))), ctx);
                            if (ew > 0) elem_w = ew;
                        }
                        if (n_elem * elem_w > 0) return n_elem * elem_w;
                    }
                    // A plain vector member, `logic [CHANNELS-1:0] valid`: its
                    // typespec is SHARED by every instance of the interface
                    // and its bounds name the interface's parameters, so they
                    // must be evaluated in the connected instance (iface_bound)
                    // -- get_width resolves names in the module being
                    // imported, where `CHANNELS` is another parameter or the
                    // interface's default.
                    if (obj && iface_inst)
                        if (auto ex = dynamic_cast<const UHDM::expr*>(obj))
                            if (ex->Typespec())
                                if (auto lt = dynamic_cast<const UHDM::logic_typespec*>(
                                        ex->Typespec()->Actual_typespec()))
                                    if (!lt->Elem_typespec() && lt->Ranges() && !lt->Ranges()->empty()) {
                                        int total = 1;
                                        for (auto r : *lt->Ranges()) {
                                            int l = 0, rr = 0;
                                            if (!iface_bound(r->Left_expr(), l) ||
                                                !iface_bound(r->Right_expr(), rr)) { total = 0; break; }
                                            total *= std::abs(l - rr) + 1;
                                        }
                                        if (total > 0) { width_from_iface_bounds = true; return total; }
                                    }
                    int sw = get_width(const_cast<UHDM::any*>(obj), ctx);
                    return (sw > 0) ? sw : 1;
                };
                // An interface UNPACKED-ARRAY signal (`req_t req_dly [0:CFG.HSK.DLY]`
                // in tcb_lite_if) is elaborated as an `array_net` under the interface
                // INSTANCE, carrying the dimension in its Range and the element type
                // in Nets()[0].  The interface DEFINITION, however, collapses it to a
                // bare element-width `logic_net` (dimension dropped) — and that is
                // what Nets()/the struct-typespec search below sample, sizing the
                // flattened wire to ONE element.  Reads of `req_dly[DLY]` (DLY>=1)
                // then fall out of bounds and resolve to X (degu SoC fetch response:
                // tcb_lite_lib_logsize2byteena `sub.req_dly[DLY].adr/.siz/.ndn`).
                // Recover the element COUNT from the elaborated instance's
                // Array_nets() so the caller can multiply the element width.
                auto iface_array_count = [&](const std::string& sig) -> int {
                    if (!iface_inst) return 1;
                    // The array_var of the same name first: for an interface
                    // whose parameter differs from the default (rp32 SoC, the
                    // DLY=0 peripheral bus), Surelog elaborates the array_var
                    // range to the instance's value (`[0:0]`) but leaves the
                    // array_net with a stale right bound (`[0:1]`).
                    auto count_of = [&](const UHDM::VectorOfrange* ranges) -> int {
                        int total = 1;
                        if (ranges)
                            for (auto r : *ranges) {
                                int lv = 0, rv = 0;
                                if (!iface_bound(r->Left_expr(), lv) || !iface_bound(r->Right_expr(), rv))
                                    return 0;
                                total *= std::abs(lv - rv) + 1;
                            }
                        return total;
                    };
                    if (!iface_inst->Array_nets()) return 1;
                    bool is_array_net = false;
                    for (auto an : *iface_inst->Array_nets())
                        is_array_net = is_array_net || std::string(an->VpiName()) == sig;
                    if (is_array_net && iface_inst->Variables())
                        for (auto var : *iface_inst->Variables())
                            if (var->UhdmType() == uhdmarray_var && std::string(var->VpiName()) == sig) {
                                int total = count_of(any_cast<const UHDM::array_var*>(var)->Ranges());
                                if (total > 0) return total;
                            }
                    for (auto an : *iface_inst->Array_nets()) {
                        if (std::string(an->VpiName()) != sig) continue;
                        int total = 1;
                        if (an->Ranges())
                            for (auto r : *an->Ranges()) {
                                if (!r->Left_expr() || !r->Right_expr()) return 1;
                                int lv = 0, rv = 0;
                                if (iface_bound(r->Left_expr(), lv) && iface_bound(r->Right_expr(), rv))
                                    total *= std::abs(lv - rv) + 1;
                                else return 1;
                            }
                        return total > 0 ? total : 1;
                    }
                    return 1;
                };
                // For an ARRAY modport port the interface TYPE name often doesn't
                // resolve (interface_type empty), so the AllInterfaces search far
                // above is skipped and `mp` stays null — and the iface_inst found
                // by the elaborated swap is a modport-less stub.  Resolve the named
                // modport from the interface DEFINITION in AllInterfaces (matched by
                // the stub's def name) so the per-field modport DIRECTIONS get
                // recorded below (degu SoC demux's `man[IFN-1:0]`: `man[i].vld` must
                // be output, not the port's blanket input, or the demux can't drive
                // tcb_per[i].vld).
                if (!mp && !modport_name.empty() && iface_inst &&
                    uhdm_design && uhdm_design->AllInterfaces()) {
                    std::string want_def = std::string(iface_inst->VpiDefName());
                    for (auto ii : *uhdm_design->AllInterfaces()) {
                        if (!want_def.empty() &&
                            std::string(ii->VpiDefName()) != want_def) continue;
                        if (ii->Modports())
                            for (auto m : *ii->Modports())
                                if (std::string(m->VpiName()) == modport_name) {
                                    mp = m; break;
                                }
                        if (mp) break;
                    }
                }
                if (mp && mp->Io_decls() && iface_inst) {
                  // An ARRAY of interface ports (`myif.man m [N]`) reports a
                  // width of -N (-1 is a single interface); create the modport
                  // field wires for EACH element as "m[e].<sig>" so a whole-array
                  // connection `.m(arr)` can bind "m[e].<sig>" to "arr[e].<sig>".
                  // An array port of ONE element (rggen's
                  // `rggen_register_if.host register_if[REGISTERS]` with
                  // REGISTERS = 1) reports width -1 like a scalar interface,
                  // so its members were created UNINDEXED (`register_if.valid`)
                  // -- while the elaborated element instance `register_if[0]`
                  // had already given the module an INDEXED set, and the
                  // generate loop writing `register_if[i].valid` drove that
                  // one.  Parents connected the unindexed, undriven set:
                  // five rggen adapters floated (301 div).  Decide the
                  // naming by the port being declared an ARRAY, not by its
                  // element count.
                  bool port_is_iface_array = false;
                  if (auto lc = uhdm_port->Low_conn())
                      if (lc->UhdmType() == uhdmref_obj)
                          if (auto a = any_cast<const UHDM::ref_obj*>(lc)->Actual_group())
                              port_is_iface_array = a->UhdmType() == uhdminterface_array;
                  int n_elem = (width < -1) ? -width : 1;
                  for (int e = 0; e < n_elem; e++) {
                    std::string elem_prefix = (width < -1 || port_is_iface_array)
                        ? portname + "[" + std::to_string(e) + "]" : portname;
                    for (auto io : *mp->Io_decls()) {
                        std::string sig_name = std::string(io->VpiName());
                        if (sig_name.empty()) continue;
                        // Record the per-field modport direction unconditionally
                        // (keyed by base port + field) so expand_interfaces can
                        // give the ARRAY elements `portname[i].sig` the right
                        // direction — even when this scalar wire already exists
                        // (created by the interface-instance import) and the
                        // creation below is skipped.
                        modport_field_dir_[module->name.str() + ":" + portname +
                                           ":" + sig_name] = io->VpiDirection();
                        // A RENAMED member (`output .Dout(dinit)`, YosysHQ/
                        // yosys#2316): the io_decl's Expr() is a ref to the
                        // interface member the port name stands for.  The
                        // module sees `<port>.Dout`; its width comes from
                        // `dinit`, and the instance pairing below connects it
                        // to `<inst>.dinit`.  Unrecorded, the pairing looked
                        // for `<inst>.Dout`, found nothing, and the renamed
                        // ports of every child were left unconnected.
                        std::string member_name = sig_name;
                        if (auto ie = io->Expr()) {
                            std::string en = std::string(ie->VpiName());
                            if (!en.empty() && en != sig_name) {
                                member_name = en;
                                modport_field_src_[module->name.str() + ":" + portname +
                                                   ":" + sig_name] = en;
                            }
                        }
                        std::string full_name = elem_prefix + "." + sig_name;
                        if (name_map.count(full_name)) continue;
                        // Find the matching net/variable in the interface
                        // so we can sample its real width and source loc.
                        const UHDM::any* width_obj = nullptr;
                        if (iface_inst->Nets()) {
                            for (auto n : *iface_inst->Nets()) {
                                if (std::string(n->VpiName()) == member_name) {
                                    width_obj = n; break;
                                }
                            }
                        }
                        if (!width_obj && iface_inst->Variables()) {
                            for (auto v : *iface_inst->Variables()) {
                                if (std::string(v->VpiName()) == member_name) {
                                    width_obj = v; break;
                                }
                            }
                        }
                        // Sample the struct typespec from the design-level
                        // interface (the local iface_inst's struct_net usually
                        // lacks a typespec) so a STRUCT signal (e.g. `req`) gets
                        // its real width — not the 1-bit default — and the
                        // field-slice handler can resolve `man[i].req.<field>`.
                        const UHDM::typespec* found_struct_ts = nullptr;
                        // The matched net's own typespec (net base carries it for
                        // logic_net AND struct_net) works even when interface_type
                        // didn't resolve, as for array modport ports.
                        // A VARIABLE too: a struct with an ENUM member is a
                        // struct_var, not a struct_net (wireguard-fpga's
                        // dpe_tuser_t bound to axis_if's `user_t tuser`), and
                        // without its struct `inp.tuser.bypass_all` read 1'x.
                        if (auto ex_w = dynamic_cast<const UHDM::expr*>(width_obj)) {
                            if (auto wrt = ex_w->Typespec())
                                if (auto ats = wrt->Actual_typespec())
                                    if (ats->UhdmType() == uhdmstruct_typespec ||
                                        ats->UhdmType() == uhdmunion_typespec)
                                        found_struct_ts = ats;
                        }
                        // Else the modport io_decl's own typespec.
                        if (!found_struct_ts)
                        if (auto io_rt = io->Typespec()) {
                            if (auto ats = io_rt->Actual_typespec())
                                if (ats->UhdmType() == uhdmstruct_typespec ||
                                    ats->UhdmType() == uhdmunion_typespec)
                                    found_struct_ts = ats;
                        }
                        // Match by interface_type, or fall back to the iface_inst's
                        // own def name (array modport ports often leave
                        // interface_type empty, and the first/stub creation pass
                        // has a null width_obj — without this `\man[i].req` stays
                        // 1-bit and the field slices overflow).
                        std::string search_def = interface_type;
                        if (search_def.empty() && iface_inst) {
                            search_def = std::string(iface_inst->VpiDefName());
                            if (search_def.find("work@") == 0) search_def = search_def.substr(5);
                        }
                        // Element width / count of an unpacked-array member
                        // whose ELEMENT is not a struct (`T din[2]` over a
                        // logic typedef): the struct search below cannot
                        // size it, and iface_array_count() finds nothing when
                        // the local iface_inst lacks the array_net -- the
                        // member then came out at its TOTAL width with no
                        // element width recorded, and `p.din[i]` in the
                        // modport module read ONE BIT (RSD LoadStoreUnit's
                        // `port.dcReadData[i]` / `port.forwardedLoadData[i]`).
                        int found_elem_w = 0, found_count = 0;
                        std::vector<std::pair<int,int>> found_dims;
                        if (!found_struct_ts && !search_def.empty() && uhdm_design &&
                            uhdm_design->AllInterfaces()) {
                            for (auto ii : *uhdm_design->AllInterfaces()) {
                                std::string dn = std::string(ii->VpiDefName());
                                if (dn.find("work@") == 0) dn = dn.substr(5);
                                if (dn != search_def || !ii->Nets()) continue;
                                for (auto n : *ii->Nets()) {
                                    if (std::string(n->VpiName()) != sig_name) continue;
                                    auto net_n = dynamic_cast<const UHDM::net*>(n);
                                    if (!net_n || !net_n->Typespec()) continue;
                                    auto ats = net_n->Typespec()->Actual_typespec();
                                    if (ats && (ats->UhdmType() == uhdmstruct_typespec ||
                                                ats->UhdmType() == uhdmunion_typespec))
                                        found_struct_ts = ats;
                                }
                                // An UNPACKED-array member (`MemoryPortMultiplexerIn
                                // mshrMemMuxIn[MSHR_NUM]`, RSD DCacheIF) lives in
                                // Array_nets(), not Nets(): take the ELEMENT type.
                                // Run this for a struct-typed member too: the
                                // element COUNT of an array member is needed
                                // whatever its element type.  It used to run only
                                // when no struct type was known, so a ONE-element
                                // array of packed structs (RSD LoadStoreUnitIF's
                                // `PhyAddrPath executedLoadAddr[LOAD_ISSUE_WIDTH]`,
                                // LOAD_ISSUE_WIDTH = 1 -- iface_array_count()
                                // cannot tell "array of one" from "not an array")
                                // had no geometry and `[i]` read bit i.
                                if (ii->Array_nets())
                                    for (auto an : *ii->Array_nets()) {
                                        if (std::string(an->VpiName()) != sig_name) continue;
                                        const UHDM::typespec* ats = nullptr;
                                        if (an->Typespec()) ats = an->Typespec()->Actual_typespec();
                                        if (ats && ats->UhdmType() == uhdmarray_typespec)
                                            if (auto et = any_cast<const UHDM::array_typespec*>(ats)->Elem_typespec())
                                                ats = et->Actual_typespec();
                                        if (!(ats && (ats->UhdmType() == uhdmstruct_typespec ||
                                                      ats->UhdmType() == uhdmunion_typespec)) &&
                                            an->Nets() && !an->Nets()->empty())
                                            if (auto n0 = dynamic_cast<const UHDM::net*>((*an->Nets())[0]))
                                                if (n0->Typespec()) ats = n0->Typespec()->Actual_typespec();
                                        if (ats && (ats->UhdmType() == uhdmstruct_typespec ||
                                                    ats->UhdmType() == uhdmunion_typespec))
                                            found_struct_ts = ats;
                                        int cnt = 1;
                                        std::vector<std::pair<int,int>> dims_here;
                                        if (an->Ranges())
                                            for (auto r : *an->Ranges()) {
                                                if (!r->Left_expr() || !r->Right_expr()) { cnt = 0; break; }
                                                RTLIL::SigSpec ls = import_expression(r->Left_expr());
                                                RTLIL::SigSpec rs = import_expression(r->Right_expr());
                                                if (ls.is_fully_const() && rs.is_fully_const()) {
                                                    cnt *= std::abs(ls.as_int() - rs.as_int()) + 1;
                                                    dims_here.push_back({std::min(ls.as_int(), rs.as_int()),
                                                                         std::abs(ls.as_int() - rs.as_int()) + 1});
                                                }
                                                else { cnt = 0; break; }
                                            }
                                        if (cnt > 0) { found_count = cnt; found_dims = dims_here; }
                                        if (ats && !found_struct_ts) {
                                            int ew = get_width_from_typespec(ats, current_instance);
                                            if (ew > 0) found_elem_w = ew;
                                        }
                                        break;
                                    }
                                if (found_struct_ts || found_elem_w > 0 || found_count >= 1) break;
                            }
                        }
                        int sig_w = width_obj ? compute_signal_width(width_obj) : 1;
                        // A member typed through the interface's OWN interface
                        // port -- tnoc_flit_if's `typedef types.tnoc_flit tnoc_flit;`
                        // over its `tnoc_types types` port -- does not resolve
                        // on a TOP-level port stub of the interface, which is
                        // the iface_inst a port bound to the enclosing module's
                        // own interface port resolves to: `receiver_if.flit`
                        // measured ONE bit while `sender_if.flit`, bound to an
                        // elaborated `mid_if[0]`, measured eight ("Resizing
                        // cell port ... flit from 8 bits to 1 bits").  Measure
                        // the member on an ELABORATED instance of the same
                        // interface where it resolves.
                        if (sig_w <= 1 && !width_from_iface_bounds && !found_struct_ts && uhdm_design &&
                            uhdm_design->TopModules() && iface_inst) {
                            std::string want = std::string(iface_inst->VpiDefName());
                            int best = 0;
                            std::function<void(const UHDM::module_inst*)> walk =
                                [&](const UHDM::module_inst* m) {
                                if (!m || best > 1) return;
                                auto try_ii = [&](const UHDM::interface_inst* ii) {
                                    if (!ii || best > 1 || std::string(ii->VpiDefName()) != want) return;
                                    const UHDM::any* o = nullptr;
                                    if (ii->Variables())
                                        for (auto v : *ii->Variables())
                                            if (std::string(v->VpiName()) == sig_name) { o = v; break; }
                                    if (!o && ii->Nets())
                                        for (auto n : *ii->Nets())
                                            if (std::string(n->VpiName()) == sig_name) { o = n; break; }
                                    if (o) {
                                        int w2 = compute_signal_width(o);
                                        if (w2 > best) best = w2;
                                    }
                                };
                                if (m->Interfaces())
                                    for (auto ii : *m->Interfaces()) try_ii(ii);
                                if (m->Interface_arrays())
                                    for (auto ia : *m->Interface_arrays())
                                        if (ia->Instances())
                                            for (auto e : *ia->Instances())
                                                try_ii(dynamic_cast<const UHDM::interface_inst*>(e));
                                if (m->Modules())
                                    for (auto c : *m->Modules()) walk(c);
                            };
                            for (auto t : *uhdm_design->TopModules()) walk(t);
                            if (best > 1) {
                                uhdm_trace("UHDM: modport member %s measured %d on an elaborated %s instance (was %d)\n",
                                    full_name.c_str(), best, want.c_str(), sig_w);
                                sig_w = best;
                            }
                        }
                        if (found_struct_ts) {
                            int sw_ts = get_width_from_typespec(found_struct_ts, current_instance);
                            if (sw_ts > 0) sig_w = sw_ts;
                            iface_signal_struct_ts_[full_name] = found_struct_ts;
                        }
                        // Restore the unpacked-array dimension the interface
                        // definition dropped (element width * element count),
                        // and record the ELEMENT width so `p.arr[i]` selects an
                        // element of the flat wire, not bit i (import_hier_path).
                        {
                            int iac = iface_array_count(sig_name);
                            // The ELABORATED array_var of the connected
                            // interface knows the count for THIS instance;
                            // the definition (found_count) has the default.
                            // rp32's tcb_lite_lib_register_request takes a
                            // `sub` on a DLY=1 bus and a `man` on a DLY=0 bus:
                            // `req_dly [0:CFG.HSK.DLY]` is 1 element on `man`,
                            // but the definition said 2, and a count of 1 from
                            // iface_array_count cannot be told from "not an
                            // array" -- `man.req_dly` came out 152 bits for a
                            // 76-bit signal (issue #1749).
                            int elab_cnt = 0, elab_ew = 0;
                            if (iface_inst && iface_inst->Variables())
                                for (auto var : *iface_inst->Variables()) {
                                    if (var->UhdmType() != uhdmarray_var ||
                                        std::string(var->VpiName()) != sig_name) continue;
                                    auto av = any_cast<const UHDM::array_var*>(var);
                                    int total = av->Ranges() && !av->Ranges()->empty() ? 1 : 0;
                                    if (av->Ranges())
                                        for (auto r : *av->Ranges()) {
                                            int lv = 0, rv = 0;
                                            if (!iface_bound(r->Left_expr(), lv) ||
                                                !iface_bound(r->Right_expr(), rv)) { total = 0; break; }
                                            total *= std::abs(lv - rv) + 1;
                                        }
                                    elab_cnt = total;
                                    if (av->Variables() && !av->Variables()->empty())
                                        elab_ew = compute_signal_width((*av->Variables())[0]);
                                    break;
                                }
                            // A struct-element member (`req_t req_dly [...]`) is an
                            // array_net, not an array_var.
                            if (elab_cnt == 0 && iface_inst && iface_inst->Array_nets())
                                for (auto an : *iface_inst->Array_nets()) {
                                    if (std::string(an->VpiName()) != sig_name) continue;
                                    int total = an->Ranges() && !an->Ranges()->empty() ? 1 : 0;
                                    if (an->Ranges())
                                        for (auto r : *an->Ranges()) {
                                            int lv = 0, rv = 0;
                                            if (!iface_bound(r->Left_expr(), lv) ||
                                                !iface_bound(r->Right_expr(), rv)) { total = 0; break; }
                                            total *= std::abs(lv - rv) + 1;
                                        }
                                    elab_cnt = total;
                                    if (an->Nets() && !an->Nets()->empty())
                                        elab_ew = compute_signal_width((*an->Nets())[0]);
                                    break;
                                }
                            if (elab_cnt >= 1) {
                                iac = elab_cnt;
                                if (!found_struct_ts && (elab_ew > 0 || found_elem_w > 0))
                                    sig_w = elab_ew > 0 ? elab_ew : found_elem_w;
                                if (found_count >= 1 && found_count != elab_cnt)
                                    found_dims.clear();   // the definition's dims are the default's
                            } else if (iac <= 1 && found_count >= 1) {
                                iac = found_count;
                                if (!found_struct_ts && found_elem_w > 0) sig_w = found_elem_w;
                            }
                            // A ONE-element array (`executedLoadData[LOAD_ISSUE_WIDTH]`
                            // with LOAD_ISSUE_WIDTH = 1 in RSD's single-lane config) is
                            // still an array: `[i]` must select the whole element, so
                            // the geometry is recorded for count 1 too.
                            if (iac > 1 || found_count >= 1) {
                                iface_array_elem_width_[full_name] = sig_w;
                                if (found_dims.size() >= 2) iface_array_dims_[full_name] = found_dims;
                            }
                            if (mode_debug)
                                uhdm_trace("UHDM: modport member geometry %s: iac=%d found_count=%d found_elem_w=%d struct=%s sig_w=%d\n",
                                    full_name.c_str(), iac, found_count, found_elem_w,
                                    found_struct_ts ? std::string(found_struct_ts->VpiName()).c_str() : "-", sig_w);
                            sig_w *= iac;
                        }
                        RTLIL::Wire* sw = module->addWire(
                            RTLIL::escape_id(full_name), sig_w);
                        if (width_obj) add_src_attribute(sw->attributes, width_obj);
                        // Record a packed struct/union typespec for this interface
                        // signal so a field access (`s.req.adr`) can slice the
                        // member later in import_hier_path.  The local iface_inst's
                        // net is often a `struct_net` (no typespec accessor); the
                        // design-level interface instance carries it as a logic_net
                        // WITH the struct_typespec, so search AllInterfaces.
                        if (!interface_type.empty() && uhdm_design &&
                            uhdm_design->AllInterfaces() &&
                            !iface_signal_struct_ts_.count(full_name)) {
                            for (auto ii : *uhdm_design->AllInterfaces()) {
                                std::string dn = std::string(ii->VpiDefName());
                                if (dn.find("work@") == 0) dn = dn.substr(5);
                                if (dn != interface_type || !ii->Nets()) continue;
                                for (auto n : *ii->Nets()) {
                                    if (std::string(n->VpiName()) != sig_name) continue;
                                    // The struct signal may be a logic_net OR a
                                    // struct_net (e.g. `req` of type req_t); the
                                    // `net` base carries Typespec() for both.
                                    auto net_n = dynamic_cast<const UHDM::net*>(n);
                                    if (!net_n) continue;
                                    auto rt = net_n->Typespec();
                                    if (rt && rt->Actual_typespec()) {
                                        auto ats = rt->Actual_typespec();
                                        if (ats->UhdmType() == uhdmstruct_typespec ||
                                            ats->UhdmType() == uhdmunion_typespec)
                                            iface_signal_struct_ts_[full_name] = ats;
                                    }
                                }
                                if (iface_signal_struct_ts_.count(full_name)) break;
                            }
                        }
                        // Remember the modport's direction for this
                        // signal so `expand_interfaces` can promote
                        // it to an input/output (rather than blanket
                        // inout inherited from the interface port).
                        sw->attributes[uid(RTLIL::escape_id("modport_direction"))] =
                            RTLIL::Const(io->VpiDirection());
                        name_map[full_name] = sw;
                        if (mode_debug)
                            uhdm_trace("UHDM: Created modport signal wire '%s' (width=%d, dir=%d)\n",
                                full_name.c_str(), sig_w, io->VpiDirection());
                    }
                  }
                } else if (iface_inst) {
                    // No modport — full interface port; mirror every signal
                    // in the interface.
                    auto add_sig = [&](const UHDM::any* obj,
                                       const std::string& sig_name) {
                        std::string full_name = portname + "." + sig_name;
                        if (name_map.count(full_name)) return;
                        int sig_w = compute_signal_width(obj) * iface_array_count(sig_name);
                        RTLIL::Wire* sw = module->addWire(
                            RTLIL::escape_id(full_name), sig_w);
                        add_src_attribute(sw->attributes, obj);
                        name_map[full_name] = sw;
                    };
                    if (iface_inst->Nets())
                        for (auto n : *iface_inst->Nets())
                            add_sig(n, std::string(n->VpiName()));
                    if (iface_inst->Variables())
                        for (auto v : *iface_inst->Variables())
                            add_sig(v, std::string(v->VpiName()));
                }
            }
        }

        // Add source attribute
        add_src_attribute(w->attributes, uhdm_port);

        // Set port direction
        if (direction == vpiInput)
            w->port_input = true;
        else if (direction == vpiOutput)
            w->port_output = true;
        else if (direction == vpiInout) {
            w->port_input = true;
            w->port_output = true;
        }

        w->port_id = module->ports.size() + 1;
        module->ports.push_back(w->name);

        // Store in maps
        wire_map[uhdm_port] = w;
        name_map[portname] = w;
        return;
    }
    
    // Check if this port has reversed bit ordering
    bool upto = false;
    int start_offset = 0;
    int left = -1, right = -1;
    
    // Try to get range information from the port's typespec
    if (uhdm_port->Typespec()) {
        auto ref_typespec = uhdm_port->Typespec();
        if (ref_typespec && ref_typespec->Actual_typespec()) {
            auto typespec = ref_typespec->Actual_typespec();
            // VHDL `bit_vector(0 to 2)` is a bit_typespec: its range must give
            // the wire's direction too, or an ASCENDING port was indexed as
            // descending (`a(2)` read the MSB instead of the LSB).
            if (typespec && typespec->UhdmType() == uhdmbit_typespec) {
                auto bt = any_cast<const UHDM::bit_typespec*>(typespec);
                if (bt->Ranges() && bt->Ranges()->size() == 1) {
                    auto range = (*bt->Ranges())[0];
                    if (range->Left_expr() && range->Right_expr()) {
                        bool saved_fcf = force_const_fold;
                        force_const_fold = true;
                        RTLIL::SigSpec ls = import_expression(range->Left_expr());
                        RTLIL::SigSpec rs = import_expression(range->Right_expr());
                        force_const_fold = saved_fcf;
                        if (ls.is_fully_const() && rs.is_fully_const() && !ls.empty() && !rs.empty()) {
                            left = ls.as_int();
                            right = rs.as_int();
                            upto = left < right;
                            start_offset = upto ? left : right;
                        }
                    }
                }
            } else
            if (typespec && typespec->UhdmType() == uhdmlogic_typespec) {
                auto logic_typespec = any_cast<const UHDM::logic_typespec*>(typespec);
                if (logic_typespec->Ranges() && !logic_typespec->Ranges()->empty()) {
                    // For packed multidimensional arrays (multiple ranges or Elem_typespec),
                    // the wire is flat - don't set upto/start_offset
                    bool is_packed_multidim = logic_typespec->Ranges()->size() > 1 ||
                                              logic_typespec->Elem_typespec() != nullptr;
                    if (!is_packed_multidim) {
                        auto range = (*logic_typespec->Ranges())[0];
                        if (range->Left_expr() && range->Right_expr()) {
                            // Force constant folding so a range built from a
                            // resolved struct-parameter field folds to a constant
                            // (e.g. `[CFG.BUS.DAT-1:0]` -> [31:0] in the degu SoC
                            // tcb_dev_gpio paramod).  Without this the `-1` becomes
                            // a $sub cell and the width silently defaults.
                            bool saved_fcf = force_const_fold;
                            force_const_fold = true;
                            RTLIL::SigSpec left_spec = import_expression(range->Left_expr());
                            RTLIL::SigSpec right_spec = import_expression(range->Right_expr());
                            force_const_fold = saved_fcf;

                            if (left_spec.is_fully_const() && right_spec.is_fully_const()) {
                                left = left_spec.as_int();
                                right = right_spec.as_int();

                                // Check if range is reversed (e.g., [0:7] instead of [7:0])
                                if (left < right) {
                                    upto = true;
                                    start_offset = left;
                                    uhdm_trace("UHDM: Port '%s' has reversed bit ordering [%d:%d]\n", portname.c_str(), left, right);
                                } else {
                                    start_offset = right;
                                    uhdm_trace("UHDM: Port '%s' has normal bit ordering [%d:%d]\n", portname.c_str(), left, right);
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // Surelog's elaborated parameterized variant may strip the unpacked
    // dimension from the port's typespec (leaving just the element
    // `logic_typespec`).  Recover it by checking the module's
    // `Array_nets()` / `Variables()` for an `array_net`/`array_var` of
    // the same name and using its dimensions to size the port wire.
    int unpacked_count = 0;
    // (size, low) of every unpacked range of the port, in declaration order.
    std::vector<std::pair<int,int>> port_dims;
    // Declared direction of each of those dims (true = ascending `[lo:hi]`).
    std::vector<bool> port_dim_asc;
    // Outer unpacked dim declared ASCENDING (`[0:N-1]`, or the `[N]`
    // shorthand)?  Then its LEFT index -- element 0 -- takes the MOST
    // significant bits of the flat port wire, the way read_slang and the
    // LRM stream operator order it.  A descending `[N-1:0]` puts element 0
    // at the LSB, which is what this importer does natively.
    bool unpacked_ascending = false;
    int unpacked_elem_w = 0;
    int unpacked_elem_low = INT_MIN;   // packed low of one element, when known
    if (current_instance) {
        // Walk the module instance's Array_nets() (unpacked-array nets).
        auto module_scope =
            dynamic_cast<const UHDM::module_inst*>(current_instance);
        if (module_scope && module_scope->Array_nets()) {
            for (auto an : *module_scope->Array_nets()) {
                if (an->VpiName() == portname) {
                    int total = 1;
                    if (an->Ranges()) {
                        for (auto r : *an->Ranges()) {
                            if (r->Left_expr() && r->Right_expr()) {
                                RTLIL::SigSpec ls = import_expression(r->Left_expr());
                                RTLIL::SigSpec rs = import_expression(r->Right_expr());
                                if (ls.is_fully_const() && rs.is_fully_const()) {
                                    if (r == (*an->Ranges())[0])
                                        unpacked_ascending = ls.as_int() < rs.as_int();
                                    total *= std::abs(ls.as_int() - rs.as_int()) + 1;
                                    port_dims.push_back({std::abs(ls.as_int() - rs.as_int()) + 1,
                                                         std::min(ls.as_int(), rs.as_int())});
                                    port_dim_asc.push_back(ls.as_int() < rs.as_int());
                                } else { total = 0; port_dims.clear(); port_dim_asc.clear(); break; }
                            }
                        }
                    }
                    int elem_w = 0;
                    int elem_low = INT_MIN;
                    if (an->Nets() && !an->Nets()->empty()) {
                        auto inner = (*an->Nets())[0];
                        elem_w = get_width(inner, current_instance);
                        // The element's packed LOW bound, when it is a plain
                        // one-range logic vector (or a scalar): a select
                        // INSIDE an element of an N-D port (`w[i][j][k][2:0]`)
                        // is relative to it.
                        if (auto ie = dynamic_cast<const UHDM::expr*>(inner)) {
                            const UHDM::any* its = ie->Typespec() ? ie->Typespec()->Actual_typespec() : nullptr;
                            if (auto lt = dynamic_cast<const UHDM::logic_typespec*>(its)) {
                                if (!lt->Ranges() || lt->Ranges()->empty()) {
                                    if (!lt->Elem_typespec()) elem_low = 0;
                                } else if (lt->Ranges()->size() == 1 && !lt->Elem_typespec()) {
                                    auto r0 = (*lt->Ranges())[0];
                                    RTLIL::SigSpec ls = import_expression(r0->Left_expr());
                                    RTLIL::SigSpec rs = import_expression(r0->Right_expr());
                                    if (ls.is_fully_const() && rs.is_fully_const() &&
                                        ls.as_int() >= rs.as_int())   // descending only
                                        elem_low = rs.as_int();
                                }
                            }
                        }
                    }
                    if (total > 0 && elem_w > 0) {
                        unpacked_count = total;
                        unpacked_elem_w = elem_w;
                        unpacked_elem_low = elem_low;
                        width = total * elem_w;
                        uhdm_trace("UHDM: Port '%s' recovered unpacked dims from "
                            "Array_nets: %d * %d = %d bits\n",
                            portname.c_str(), elem_w, total, width);
                    }
                    break;
                }
            }
        }
        // Same recovery for an unpacked-array port that presents as an
        // array_VAR rather than an array_net — which is what happens as soon
        // as the port is written procedurally (`always_comb out_o[i] = ...`).
        // Only Array_nets() was searched, so such a port kept the width of a
        // SINGLE ELEMENT: CVA6 hpdcache_mem_resp_demux's
        // `output resp_t mem_resp_o [N-1:0]` came out 69 bits instead of 138,
        // while its sibling `mem_resp_valid_o` (an array_net) was recovered
        // correctly.
        if (unpacked_count == 0 && module_scope && module_scope->Variables()) {
            for (auto v : *module_scope->Variables()) {
                if (v->VpiName() != portname) continue;
                auto av = dynamic_cast<const UHDM::array_var*>(v);
                if (!av) break;
                int total = 1;
                if (av->Ranges()) {
                    // The bound is typically `[N-1:0]` — an operation over a
                    // parameter, which needs forcing like every other
                    // compile-time-constant dimension.
                    bool saved_fcf = force_const_fold;
                    force_const_fold = true;
                    for (auto r : *av->Ranges()) {
                        if (r->Left_expr() && r->Right_expr()) {
                            RTLIL::SigSpec ls = import_expression(r->Left_expr());
                            RTLIL::SigSpec rs = import_expression(r->Right_expr());
                            if (ls.is_fully_const() && rs.is_fully_const()) {
                                if (r == (*av->Ranges())[0])
                                    unpacked_ascending = ls.as_int() < rs.as_int();
                                total *= std::abs(ls.as_int() - rs.as_int()) + 1;
                                port_dims.push_back({std::abs(ls.as_int() - rs.as_int()) + 1,
                                                     std::min(ls.as_int(), rs.as_int())});
                                port_dim_asc.push_back(ls.as_int() < rs.as_int());
                            } else { total = 0; port_dims.clear(); port_dim_asc.clear(); break; }
                        }
                    }
                    force_const_fold = saved_fcf;
                }
                int elem_w = 0;
                if (av->Variables() && !av->Variables()->empty())
                    elem_w = get_width((*av->Variables())[0], current_instance);
                if (elem_w <= 0 && av->Typespec())
                    if (auto ats = dynamic_cast<const UHDM::array_typespec*>(
                            av->Typespec()->Actual_typespec()))
                        if (auto et = ats->Elem_typespec())
                            if (auto a = et->Actual_typespec())
                                elem_w = get_width_from_typespec(a, current_instance);
                if (total > 0 && elem_w > 0) {
                    unpacked_count = total;
                    unpacked_elem_w = elem_w;
                    width = total * elem_w;
                    uhdm_trace("UHDM: Port '%s' recovered unpacked dims from "
                        "Variables (array_var): %d * %d = %d bits\n",
                        portname.c_str(), elem_w, total, width);
                }
                break;
            }
        }
    }

    RTLIL::Wire* w = create_wire(portname, width, upto, start_offset);

    // Add source attribute
    add_src_attribute(w->attributes, uhdm_port);

    // User attributes on the port declaration (`(* keep *) input [3:0] b;`,
    // a `(* checkrtl_waive *)`): Surelog puts them on the port AND on the
    // net it wraps, and import_net never sees a port's net, so without this
    // the port wire carried `\src` alone (issue #1918).
    if (uhdm_port->Attributes())
        for (auto attr : *uhdm_port->Attributes()) {
            std::string an = std::string(attr->VpiName());
            if (!an.empty())
                w->attributes[uid(RTLIL::escape_id(an))] = import_attribute_value(attr);
        }
    if (auto lc = uhdm_port->Low_conn())
        if (auto ref = any_cast<const ref_obj*>(lc))
            import_attributes(w->attributes, ref->Actual_group());

    // A packed-array-of-struct PORT (`fu_data_t [NrALUs-1:0] fu_data_i`)
    // presents with an EMPTY-Ranges logic_typespec (the outer dim isn't there
    // for a type-param struct element), so the logic_typespec metadata block
    // below can't tag it.  Its packed_array_var is reachable via the port's
    // Low_conn ref_obj — use it to set the packed-element metadata so
    // import_bit_select element-indexes `port[i]` as element i.  Without this
    // CVA6 alu_wrapper `.fu_data_i(fu_data_i[0])` wired a single bit instead of
    // the 207-bit element, resizing the alu port from 1 at flatten.
    if (auto lc = uhdm_port->Low_conn()) {
        if (lc->UhdmType() == uhdmref_obj) {
            auto ag = any_cast<const UHDM::ref_obj*>(lc)->Actual_group();
            const UHDM::VectorOfrange* prg = nullptr;
            const UHDM::VectorOfany* pel = nullptr;
            if (ag && ag->UhdmType() == uhdmpacked_array_var) {
                auto pav = any_cast<const UHDM::packed_array_var*>(ag);
                prg = pav->Ranges();
                pel = pav->Elements();
            } else if (ag && ag->UhdmType() == uhdmpacked_array_net) {
                // NET-side analog (a wrapper module's own
                // `btb_prediction_t [N-1:0]` output elaborates the port net
                // as a packed_array_net).
                auto pan = any_cast<const UHDM::packed_array_net*>(ag);
                prg = pan->Ranges();
                pel = pan->Elements();
            }
            if (prg || pel) {
                int outer_l = -1, outer_r = -1;
                if (prg && !prg->empty()) {
                    auto r0 = (*prg)[0];
                    if (r0->Left_expr() && r0->Right_expr()) {
                        RTLIL::SigSpec l = import_expression(r0->Left_expr());
                        RTLIL::SigSpec r = import_expression(r0->Right_expr());
                        if (l.is_fully_const() && r.is_fully_const()) {
                            outer_l = l.as_int();
                            outer_r = r.as_int();
                        }
                    }
                }
                int elem_w = 0;
                if (pel && !pel->empty())
                    elem_w = get_width((*pel)[0], current_instance);
                // More than one packed dimension on the port's variable
                // (`s_t [1:0][4:1] mesh_i`): Elements()[0] is the LEAF
                // struct, but `mesh_i[i]` selects a whole ROW of the outer
                // dimension; record the leaf width alongside.
                int leaf_w9 = elem_w;
                if (prg && prg->size() > 1 && outer_l >= 0 && outer_r >= 0) {
                    int outer_size = abs(outer_l - outer_r) + 1;
                    if (outer_size > 0 && w->width > 0 && w->width % outer_size == 0 &&
                        w->width / outer_size > elem_w)
                        elem_w = w->width / outer_size;
                }
                if (elem_w > 1 && outer_l >= 0 && outer_r >= 0) {
                    if (leaf_w9 > 1 && leaf_w9 < elem_w &&
                        !w->attributes.count(uid(RTLIL::escape_id("packed_leaf_width"))))
                        w->attributes[uid(RTLIL::escape_id("packed_leaf_width"))] = RTLIL::Const(leaf_w9);
                    w->attributes[uid(RTLIL::escape_id("packed_elem_width"))] = RTLIL::Const(elem_w);
                    w->attributes[uid(RTLIL::escape_id("packed_outer_left"))] = RTLIL::Const(outer_l);
                    w->attributes[uid(RTLIL::escape_id("packed_outer_right"))] = RTLIL::Const(outer_r);
                    uhdm_trace("UHDM: Port '%s' packed_array_var (Low_conn): elem_width=%d outer=[%d:%d]\n",
                        portname.c_str(), elem_w, outer_l, outer_r);
                    // The port's own typespec often carries only the ELEMENT
                    // type (`btb_prediction_t [INSTR_PER_FETCH-1:0]` sized the
                    // wire to ONE 65-bit element — CVA6 btb's output was half
                    // its real width and the miter had no matching port).
                    // Resize to the full array width.
                    int total = elem_w * (std::abs(outer_l - outer_r) + 1);
                    if (w->width < total) {
                        uhdm_trace("UHDM: Port '%s' resized %d -> %d (packed array of %d elements)\n",
                            portname.c_str(), w->width, total,
                            std::abs(outer_l - outer_r) + 1);
                        w->width = total;
                    }
                }
            }
        }
    }

    // If we recovered unpacked dims from Array_nets above, also create per-
    // element wires `\name[0..N-1]` and connect them to slices of the flat
    // port wire so `import_bit_select` resolves `name[i]` as a full element.
    if (unpacked_count > 0 && unpacked_elem_w > 0) {
        for (int i = 0; i < unpacked_count; i++) {
            std::string ename = portname + "[" + std::to_string(i) + "]";
            RTLIL::IdString eid = uid(RTLIL::escape_id(ename));
            if (!module->wire(eid)) {
                RTLIL::Wire* ew = module->addWire(eid, unpacked_elem_w);
                add_src_attribute(ew->attributes, uhdm_port);
                RTLIL::SigSpec slice =
                    RTLIL::SigSpec(w).extract(i * unpacked_elem_w, unpacked_elem_w);
                // An OUTPUT port is assembled from its per-element wires
                // (flat ← element) ONLY when the elements are actually driven
                // individually — a per-element process/continuous assign, or a
                // pass-through of a child instance's per-element output (e.g.
                // `always_comb out_o[i]=…`).  When the output is instead driven
                // AS A WHOLE (`assign q_o = q`, ibex_id_stage imd_val_q_ex_o),
                // the element wires are undriven, so assembling the flat from
                // them injects X and multi-drives the flat that the whole-assign
                // already drives; there the elements must be read-aliases of the
                // flat wire (element ← flat), same as an input.
                bool out_elem_driven =
                    direction == vpiOutput &&
                    proc_elem_written.count(portname) > 0;
                if (out_elem_driven)
                    module->connect(slice, RTLIL::SigSpec(ew));
                else
                    module->connect(RTLIL::SigSpec(ew), slice);
                name_map[ename] = ew;
            }
        }
        // Geometry for reverse_unpacked_array_ports(), ASCENDING dims only:
        // there the left index (element 0) belongs at the MSB.
        // With several dims EACH one is laid out in its declared order (the
        // LRM stream order, outermost first): an ascending INNER dim under a
        // descending outer one (`x [3:0][0:2]`) was left descending, and an
        // ascending outer over a descending inner was reversed whole --
        // either way the flat port disagreed with read_slang element by
        // element.  "unpacked_dim_geom" carries every dim's size and
        // direction for the general permutation.
        bool any_dim_asc = false;
        for (bool a : port_dim_asc) any_dim_asc |= a;
        if (unpacked_ascending || (port_dims.size() >= 2 && any_dim_asc &&
                                   port_dim_asc.size() == port_dims.size())) {
            w->attributes[uid(RTLIL::escape_id("unpacked_count"))] =
                RTLIL::Const(unpacked_count);
            w->attributes[uid(RTLIL::escape_id("unpacked_elem_width"))] =
                RTLIL::Const(unpacked_elem_w);
            if (port_dims.size() >= 2 && port_dim_asc.size() == port_dims.size()) {
                std::string g;
                for (size_t k = 0; k < port_dims.size(); k++) {
                    if (!g.empty()) g += ",";
                    g += std::to_string(port_dims[k].first) + (port_dim_asc[k] ? ":a" : ":d");
                }
                w->attributes[uid(RTLIL::escape_id("unpacked_dim_geom"))] = RTLIL::Const(g);
            }
        }
        // A 2-D unpacked port (`input logic [4:0] x [2][2]`): the same
        // geometry the internal 2-D flat arrays carry (uhdm2rtlil.cpp), so
        // the var_select read of `x[i][j]` lands on element i*C+j.  Without
        // it the read took the first index as the element and the second
        // as a BIT of it -- one bit of each 5-bit register number in RSD's
        // ReadyBitTable (`readyRA[i*SRC_OP_NUM + j] = dispatchedSrcRegNum[i][j]`).
        // Three or more unpacked dims (`input logic en [1:0][0:0][3:1]`,
        // YosysHQ/yosys#5878): the per-element wires above are numbered
        // FLAT, so a var_select that took its first index as the element
        // read `en[i]` -- flat element i -- whatever the other indices said.
        // Stamp every dim, outer -> inner, as "size:low,size:low,..." for the
        // var_select reader.  Only for a DESCENDING outer dim: an ascending
        // one is reversed later by reverse_unpacked_array_ports().
        if (port_dims.size() >= 3 && unpacked_elem_w > 0 && !unpacked_ascending) {
            std::string g;
            for (auto& d : port_dims) {
                if (!g.empty()) g += ",";
                g += std::to_string(d.first) + ":" + std::to_string(d.second);
            }
            w->attributes[uid(RTLIL::escape_id("unpacked_elem_width"))] = RTLIL::Const(unpacked_elem_w);
            w->attributes[uid(RTLIL::escape_id("unpacked_nd_dims"))] = RTLIL::Const(g);
            if (unpacked_elem_low != INT_MIN)
                w->attributes[uid(RTLIL::escape_id("unpacked_nd_elem_low"))] = RTLIL::Const(unpacked_elem_low);
        }
        if (port_dims.size() == 2 && port_dims[1].first > 1 && unpacked_elem_w > 0) {
            w->attributes[uid(RTLIL::escape_id("unpacked_elem_width"))] = RTLIL::Const(unpacked_elem_w);
            w->attributes[uid(RTLIL::escape_id("unpacked_outer_low"))]  = RTLIL::Const(port_dims[0].second);
            w->attributes[uid(RTLIL::escape_id("unpacked_outer_size"))] = RTLIL::Const(port_dims[0].first);
            w->attributes[uid(RTLIL::escape_id("unpacked_inner_low"))]  = RTLIL::Const(port_dims[1].second);
            w->attributes[uid(RTLIL::escape_id("unpacked_inner_size"))] = RTLIL::Const(port_dims[1].first);
        }
    }

    // Store packed array metadata for use in bit_select handling
    if (uhdm_port->Typespec()) {
        auto ref_ts = uhdm_port->Typespec();
        if (ref_ts && ref_ts->Actual_typespec()) {
            auto ts = ref_ts->Actual_typespec();
            if (ts->UhdmType() == uhdmlogic_typespec) {
                auto lts = any_cast<const UHDM::logic_typespec*>(ts);
                if (lts->Ranges() && !lts->Ranges()->empty()) {
                    int packed_elem_width = 0;
                    int packed_leaf_width = 1;
                    int packed_outer_left = -1, packed_outer_right = -1;

                    auto first_range = (*lts->Ranges())[0];
                    if (first_range->Left_expr() && first_range->Right_expr()) {
                        RTLIL::SigSpec fl = import_expression(first_range->Left_expr());
                        RTLIL::SigSpec fr = import_expression(first_range->Right_expr());
                        if (fl.is_fully_const() && fr.is_fully_const()) {
                            packed_outer_left = fl.as_int();
                            packed_outer_right = fr.as_int();
                        }
                    }

                    if (lts->Ranges()->size() > 1) {
                        packed_elem_width = 1;
                        for (size_t i = 1; i < lts->Ranges()->size(); i++) {
                            auto rng = (*lts->Ranges())[i];
                            if (rng->Left_expr() && rng->Right_expr()) {
                                RTLIL::SigSpec rl = import_expression(rng->Left_expr());
                                RTLIL::SigSpec rr = import_expression(rng->Right_expr());
                                if (rl.is_fully_const() && rr.is_fully_const())
                                    packed_elem_width *= abs(rl.as_int() - rr.as_int()) + 1;
                            }
                        }
                        // With a TYPEDEF element type the Ranges() hold only the
                        // DECLARED dimensions; the leaf's own width lives in
                        // Elem_typespec, so the product above undercounts the
                        // element by exactly that factor.  RSD declares
                        //   IssueQueueIndexPath [DISPATCH_WIDTH-1:0][SRC_REG_NUM-1:0]
                        //       dispatchedSrcRegPtr
                        // with `typedef logic [2:0] IssueQueueIndexPath`: the wire
                        // is DISPATCH_WIDTH*SRC_REG_NUM*3 bits and the element is
                        // SRC_REG_NUM*3, but this stamped SRC_REG_NUM.  Keep the
                        // leaf separately -- the reader needs all three numbers
                        // (outer, middle, leaf) to resolve `ptr[i][j]`, and with
                        // only two it selected ONE BIT per index.
                        if (lts->Elem_typespec() &&
                            lts->Elem_typespec()->Actual_typespec()) {
                            int lw = get_width_from_typespec(
                                lts->Elem_typespec()->Actual_typespec(), nullptr);
                            if (lw > 1) {
                                packed_leaf_width = lw;
                                packed_elem_width *= lw;
                            }
                        }
                    } else if (lts->Elem_typespec() != nullptr) {
                        auto elem_ref = lts->Elem_typespec();
                        if (elem_ref->Actual_typespec()) {
                            auto elem_actual = elem_ref->Actual_typespec();
                            if (elem_actual->UhdmType() == uhdmlogic_typespec) {
                                auto elem_logic = dynamic_cast<const UHDM::logic_typespec*>(elem_actual);
                                if (elem_logic && elem_logic->Elem_typespec() != nullptr &&
                                    elem_logic->Elem_typespec()->Actual_typespec()) {
                                    packed_elem_width = get_width_from_typespec(
                                        elem_logic->Elem_typespec()->Actual_typespec(), nullptr);
                                } else {
                                    packed_elem_width = get_width_from_typespec(elem_actual, nullptr);
                                }
                            } else {
                                packed_elem_width = get_width_from_typespec(elem_actual, nullptr);
                            }
                        }
                    }

                    if (packed_elem_width > 1) {
                        w->attributes[uid(RTLIL::escape_id("packed_elem_width"))] = RTLIL::Const(packed_elem_width);
                        w->attributes[uid(RTLIL::escape_id("packed_outer_left"))] = RTLIL::Const(packed_outer_left);
                        w->attributes[uid(RTLIL::escape_id("packed_outer_right"))] = RTLIL::Const(packed_outer_right);
                        if (packed_leaf_width > 1)
                            w->attributes[uid(RTLIL::escape_id("packed_leaf_width"))] =
                                RTLIL::Const(packed_leaf_width);
                        uhdm_trace("UHDM: Port '%s' packed array: elem_width=%d, outer=[%d:%d], leaf=%d\n",
                            portname.c_str(), packed_elem_width, packed_outer_left, packed_outer_right,
                            packed_leaf_width);
                    }
                }
            }
            // Unpacked-array port (e.g. `input ptab_dat_t iP [4]`).  The
            // flat port wire is sized at `elem_w * count`; additionally
            // create per-element wires `\name[0..N-1]` and connect each
            // to the corresponding slice of the flat port wire so
            // `import_bit_select` resolves `iP[i]` as a full element
            // rather than a single-bit select.
            if (ts->UhdmType() == uhdmarray_typespec) {
                auto ats = any_cast<const UHDM::array_typespec*>(ts);
                int elem_w = 0;
                if (ats->Elem_typespec() && ats->Elem_typespec()->Actual_typespec())
                    elem_w = get_width_from_typespec(
                        ats->Elem_typespec()->Actual_typespec(), current_instance);
                int total = 0;
                bool ts_ascending = false;
                if (ats->Ranges()) {
                    total = 1;
                    for (auto r : *ats->Ranges()) {
                        if (r->Left_expr() && r->Right_expr()) {
                            RTLIL::SigSpec lspec = import_expression(r->Left_expr());
                            RTLIL::SigSpec rspec = import_expression(r->Right_expr());
                            if (lspec.is_fully_const() && rspec.is_fully_const()) {
                                if (r == (*ats->Ranges())[0])
                                    ts_ascending = lspec.as_int() < rspec.as_int();
                                total *= std::abs(lspec.as_int() - rspec.as_int()) + 1;
                            } else { total = 0; break; }
                        }
                    }
                }
                if (elem_w > 0 && total > 0 && (long long)elem_w * total == w->width) {
                    for (int i = 0; i < total; i++) {
                        std::string ename = portname + "[" + std::to_string(i) + "]";
                        RTLIL::IdString eid = uid(RTLIL::escape_id(ename));
                        if (!module->wire(eid)) {
                            RTLIL::Wire* ew = module->addWire(eid, elem_w);
                            add_src_attribute(ew->attributes, uhdm_port);
                            RTLIL::SigSpec slice = RTLIL::SigSpec(w).extract(i * elem_w, elem_w);
                            if (direction == vpiOutput)
                                module->connect(slice, RTLIL::SigSpec(ew));
                            else
                                module->connect(RTLIL::SigSpec(ew), slice);
                            name_map[ename] = ew;
                        }
                    }
                    uhdm_trace("UHDM: Port '%s' unpacked array: elem_w=%d, count=%d\n",
                        portname.c_str(), elem_w, total);
                    if (ts_ascending) {
                        w->attributes[uid(RTLIL::escape_id("unpacked_count"))] =
                            RTLIL::Const(total);
                        w->attributes[uid(RTLIL::escape_id("unpacked_elem_width"))] =
                            RTLIL::Const(elem_w);
                    }
                }
            }
        }
    }

    // Type-parameter packed-array port (`addr_t [N-1:0]`, addr_t a `parameter
    // type`): the port typespec is not a plain logic/array typespec so
    // packed_elem_width was not set above, and get_width on the type-param
    // element returns 1 — so `d_i[i]` would read a single bit.  Recover the
    // element width from the Low_conn packed_array_var's OUTER range and the flat
    // wire width (total/outer_size).  CVA6 tc_sram addr_i/rdata_o (addr_t/data_t
    // [NumPorts-1:0]); without this the SRAM read/write address is 1-bit.
    if (w && w->width > 1 &&
        !w->attributes.count(uid(RTLIL::escape_id("packed_elem_width")))) {
        const UHDM::packed_array_var* pav = nullptr;
        if (auto lc = uhdm_port->Low_conn())
            if (lc->UhdmType() == uhdmref_obj)
                if (auto ag = any_cast<const UHDM::ref_obj*>(lc)->Actual_group())
                    if (ag->UhdmType() == uhdmpacked_array_var)
                        pav = any_cast<const UHDM::packed_array_var*>(ag);
        if (pav && pav->Ranges() && !pav->Ranges()->empty()) {
            auto r0 = (*pav->Ranges())[0];
            int ol = -1, orr = -1;
            if (r0->Left_expr() && r0->Right_expr()) {
                RTLIL::SigSpec l = import_expression(r0->Left_expr());
                RTLIL::SigSpec r = import_expression(r0->Right_expr());
                if (l.is_fully_const() && r.is_fully_const()) {
                    ol = l.as_int();
                    orr = r.as_int();
                }
            }
            if (ol >= 0 && orr >= 0) {
                int osz = std::abs(ol - orr) + 1;
                if (osz > 0 && w->width % osz == 0 && w->width / osz > 1) {
                    int ew = w->width / osz;
                    w->attributes[uid(RTLIL::escape_id("packed_elem_width"))] = RTLIL::Const(ew);
                    w->attributes[uid(RTLIL::escape_id("packed_outer_left"))] = RTLIL::Const(ol);
                    w->attributes[uid(RTLIL::escape_id("packed_outer_right"))] = RTLIL::Const(orr);
                    uhdm_trace("UHDM: Port '%s' type-param packed array: elem_w=%d outer=[%d:%d]\n",
                        portname.c_str(), ew, ol, orr);
                }
            }
        }
    }

    // Check if port is signed
    if (auto ref_typespec = uhdm_port->Typespec()) {
        // Check if typespec indicates signed
        bool is_signed = false;
        const UHDM::typespec* actual_typespec = nullptr;
        
        if (ref_typespec->Actual_typespec()) {
            actual_typespec = ref_typespec->Actual_typespec();
        }
        
        if (actual_typespec) {
            switch (actual_typespec->UhdmType()) {
                case uhdmlogic_typespec:
                    if (auto logic_ts = dynamic_cast<const UHDM::logic_typespec*>(actual_typespec)) {
                        is_signed = logic_ts->VpiSigned();
                    }
                    break;
                case uhdmint_typespec:
                    if (auto ts = dynamic_cast<const UHDM::int_typespec*>(actual_typespec))
                        is_signed = ts->VpiSigned();
                    break;
                case uhdminteger_typespec:
                    if (auto ts = dynamic_cast<const UHDM::integer_typespec*>(actual_typespec))
                        is_signed = ts->VpiSigned();
                    break;
                case uhdmbyte_typespec:
                    if (auto ts = dynamic_cast<const UHDM::byte_typespec*>(actual_typespec))
                        is_signed = ts->VpiSigned();
                    break;
                case uhdmshort_int_typespec:
                    if (auto ts = dynamic_cast<const UHDM::short_int_typespec*>(actual_typespec))
                        is_signed = ts->VpiSigned();
                    break;
                case uhdmlong_int_typespec:
                    if (auto ts = dynamic_cast<const UHDM::long_int_typespec*>(actual_typespec))
                        is_signed = ts->VpiSigned();
                    break;
                case uhdmstruct_typespec:
                    // `struct packed signed {...}` (sv-tests
                    // packed-and-signed-structures): the whole vector is signed.
                    if (auto ts = dynamic_cast<const UHDM::struct_typespec*>(actual_typespec))
                        is_signed = ts->VpiSigned();
                    break;
                default:
                    // Other typespec types are not handled
                    break;
            }

            if (is_signed) {
                uhdm_trace("UHDM: Port '%s' is signed\n", portname.c_str());
                w->is_signed = true;
            }
        }
    }
    
    // Set port direction
    if (direction == vpiInput)
        w->port_input = true;
    else if (direction == vpiOutput)
        w->port_output = true;
    else if (direction == vpiInout) {
        w->port_input = true;
        w->port_output = true;
    }
    
    w->port_id = module->ports.size() + 1;
    module->ports.push_back(w->name);
    
    // Store in maps
    wire_map[uhdm_port] = w;
    name_map[portname] = w;
}

// Import a net
void UhdmImporter::import_net(const net* uhdm_net, const UHDM::instance* inst) {
    std::string netname = std::string(uhdm_net->VpiName());
    
    // Handle empty net names
    if (netname.empty()) {
        log_warning("UHDM: Net has empty name, using default name 'unnamed_net'\n");
        netname = "unnamed_net";
    }
    
    if (mode_debug)
        log("  Importing net: %s\n", netname.c_str());
    
    // If already created as port, still check signedness from the net object
    // (ports don't carry VpiSigned, but the corresponding net does)
    if (name_map.count(netname)) {
        RTLIL::Wire* w = name_map[netname];
        if (w && !w->is_signed && uhdm_net->VpiSigned()) {
            uhdm_trace("UHDM: Net '%s' already exists as port, updating signedness from net VpiSigned\n", netname.c_str());
            w->is_signed = true;
        }
        int net_type = uhdm_net->VpiNetType();
        if (net_type == vpiWand)
            w->set_bool_attribute(ID::wand);
        else if (net_type == vpiWor)
            w->set_bool_attribute(ID::wor);
        log_flush();
        return;
    }
    
    // Also check if wire already exists in module
    RTLIL::IdString wire_id = uid(RTLIL::escape_id(netname));
    if (module->wire(wire_id)) {
        uhdm_trace("UHDM: Wire '%s' already exists in module, skipping net import\n", ustr(wire_id).c_str());
        // Still update signedness if the net marks it as signed
        RTLIL::Wire* existing_w = module->wire(wire_id);
        if (existing_w && !existing_w->is_signed && uhdm_net->VpiSigned()) {
            uhdm_trace("UHDM: Net '%s' (existing wire): updating is_signed from VpiSigned\n", ustr(wire_id).c_str());
            existing_w->is_signed = true;
        }
        log_flush();
        return;
    }
    
    // Also skip if this is a memory that was already created
    if (module->memories.count(wire_id) > 0) {
        uhdm_trace("UHDM: Net '%s' already exists as memory, skipping net import\n", netname.c_str());
        log_flush();
        return;
    }
    
    // Check if this net should be imported as a memory.  A net assigned as a
    // WHOLE (`assign Perm = get_perm(Seed);` on `int unsigned Perm [R][W]`,
    // common_cells cc_sub_per_hash) cannot be a $mem: nothing can drive a
    // memory wholesale, and the elaborated array_var pass makes the same net
    // a flat wire.  The definition pass turned it into a memory, the whole
    // assign then pre-created a wire under the memory's name and
    // `addWire` asserted (`count_id(wire->name) == 0`).
    // An array whose ELEMENTS are instance port actuals (`.state_out(crc_next[n])`
    // in a generate loop -- verilog-ethernet axis_eth_fcs) is driven by those
    // instances and must stay per-element wires; the array_var sites already
    // honour inst_elem_written_arrays, this NET branch did not, so a dead
    // dynamic read (`crc_next[i]` under `if (KEEP_ENABLE)` with KEEP_ENABLE=0)
    // made it a writer-less $memory whose $memrd returned X (297 co-sim
    // divergences, formal differs).
    if (is_memory_array(uhdm_net) && !async_reset_filled_arrays.count(netname) &&
        !whole_array_accessed_names.count(netname) &&
        !inst_elem_written_arrays.count(netname)) {
        uhdm_trace("UHDM: Net '%s' has both packed and unpacked dimensions - creating memory\n", netname.c_str());
        
        // Get packed dimension (width) and unpacked dimension (size).
        int width = 1;
        int size = 1;
        std::vector<int> net_dim_sizes, net_dim_los;
        if (uhdm_net->Typespec()) {
            auto ref_typespec = uhdm_net->Typespec();
            const UHDM::typespec* typespec = nullptr;

            if (ref_typespec && ref_typespec->Actual_typespec()) {
                typespec = ref_typespec->Actual_typespec();
            }
            if (typespec && typespec->UhdmType() == uhdmlogic_typespec) {
                auto logic_typespec = any_cast<const UHDM::logic_typespec*>(typespec);
                width = get_width_from_typespec(logic_typespec, inst);
            } else if (typespec && typespec->UhdmType() == uhdmarray_typespec) {
                // Typedef'd unpacked array (`ram16x4_t mem;`): width comes from
                // the element typespec, size from the unpacked range(s).
                auto ats = dynamic_cast<const UHDM::array_typespec*>(typespec);
                if (ats) {
                    if (auto et = ats->Elem_typespec()) {
                        if (auto a = et->Actual_typespec())
                            width = get_width_from_typespec(a, inst);
                    }
                    int range_total = 1;
                    if (ats->Ranges()) {
                        for (auto r : *ats->Ranges()) {
                            if (r->Left_expr() && r->Right_expr()) {
                                RTLIL::SigSpec lspec = import_expression(r->Left_expr());
                                RTLIL::SigSpec rspec = import_expression(r->Right_expr());
                                if (lspec.is_fully_const() && rspec.is_fully_const()) {
                                    range_total *= std::abs(lspec.as_int() - rspec.as_int()) + 1;
                                    net_dim_sizes.push_back(std::abs(lspec.as_int() - rspec.as_int()) + 1);
                                    net_dim_los.push_back(std::min(lspec.as_int(), rspec.as_int()));
                                }
                            }
                        }
                    }
                    size = range_total;
                }
            } else {
                log_warning("UHDM: Net '%s' detected as memory but has no recognized array typespec\n", netname.c_str());
            }
        }
        
        // Create RTLIL memory object
        RTLIL::IdString mem_id = uid(RTLIL::escape_id(netname));
        RTLIL::Memory* memory = new RTLIL::Memory(module);
        memory->name = mem_id;
        memory->width = width;
        memory->size = size;
        memory->start_offset = 0;
        stamp_mem_unpacked_dims(memory, net_dim_sizes, net_dim_los);
        
        // Add source attribute
        add_src_attribute(memory->attributes, uhdm_net);
        import_attributes(memory->attributes, uhdm_net);
        
        // Add memory to module
        module->memories[mem_id] = memory;
        
        if (mode_debug)
            uhdm_trace("    Created memory: %s (width=%d, size=%d)\n", ustr(mem_id).c_str(), width, size);
        
        // Don't create a wire for memory arrays
        return;
    }
    
    // Normal net - create as wire
    int width = get_width(uhdm_net, inst);
    
    // Check if this net has reversed bit ordering
    bool upto = false;
    int start_offset = 0;
    int left = -1, right = -1;
    
    // Try to get range information from the net's typespec
    if (uhdm_net->Typespec()) {
        auto ref_typespec = uhdm_net->Typespec();
        if (ref_typespec && ref_typespec->Actual_typespec()) {
            auto typespec = ref_typespec->Actual_typespec();
            // VHDL `bit_vector(0 to 2)` is a bit_typespec: its range must give
            // the wire's direction too, or an ASCENDING port was indexed as
            // descending (`a(2)` read the MSB instead of the LSB).
            if (typespec && typespec->UhdmType() == uhdmbit_typespec) {
                auto bt = any_cast<const UHDM::bit_typespec*>(typespec);
                if (bt->Ranges() && bt->Ranges()->size() == 1) {
                    auto range = (*bt->Ranges())[0];
                    if (range->Left_expr() && range->Right_expr()) {
                        bool saved_fcf = force_const_fold;
                        force_const_fold = true;
                        RTLIL::SigSpec ls = import_expression(range->Left_expr());
                        RTLIL::SigSpec rs = import_expression(range->Right_expr());
                        force_const_fold = saved_fcf;
                        if (ls.is_fully_const() && rs.is_fully_const() && !ls.empty() && !rs.empty()) {
                            left = ls.as_int();
                            right = rs.as_int();
                            upto = left < right;
                            start_offset = upto ? left : right;
                        }
                    }
                }
            } else
            if (typespec && typespec->UhdmType() == uhdmlogic_typespec) {
                auto logic_typespec = any_cast<const UHDM::logic_typespec*>(typespec);
                if (logic_typespec->Ranges() && !logic_typespec->Ranges()->empty()) {
                    // For packed multidimensional arrays (multiple ranges or Elem_typespec),
                    // the wire is flat - don't set upto/start_offset
                    bool is_packed_multidim = logic_typespec->Ranges()->size() > 1 ||
                                              logic_typespec->Elem_typespec() != nullptr;
                    if (!is_packed_multidim) {
                        auto range = (*logic_typespec->Ranges())[0];
                        if (range->Left_expr() && range->Right_expr()) {
                            // Force constant folding so a range built from a
                            // resolved struct-parameter field folds to a constant
                            // (e.g. `[CFG.BUS.DAT-1:0]` -> [31:0] in the degu SoC
                            // tcb_dev_gpio paramod).  Without this the `-1` becomes
                            // a $sub cell and the width silently defaults.
                            bool saved_fcf = force_const_fold;
                            force_const_fold = true;
                            RTLIL::SigSpec left_spec = import_expression(range->Left_expr());
                            RTLIL::SigSpec right_spec = import_expression(range->Right_expr());
                            force_const_fold = saved_fcf;

                            if (left_spec.is_fully_const() && right_spec.is_fully_const()) {
                                left = left_spec.as_int();
                                right = right_spec.as_int();

                                // Check if range is reversed (e.g., [0:7] instead of [7:0])
                                if (left < right) {
                                    upto = true;
                                    start_offset = left;
                                    uhdm_trace("UHDM: Net '%s' has reversed bit ordering [%d:%d]\n", netname.c_str(), left, right);
                                } else {
                                    start_offset = right;
                                    uhdm_trace("UHDM: Net '%s' has normal bit ordering [%d:%d]\n", netname.c_str(), left, right);
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    RTLIL::Wire* w = create_wire(netname, width, upto, start_offset);
    add_src_attribute(w->attributes, uhdm_net);

    // Same as the variable path: when the width above was recovered from the
    // def view (`wire req_t [2:0] app_req` -- elaboration keeps only `req_t`
    // on the net), stamp the element stride so `app_req[k]` slices ELEMENTS.
    // Without it the widened net was still bit-selected: `app_req[1] =
    // kmac_data_o` connected ONE bit (caliptra-ss lc_ctrl).
    if (auto mi = dynamic_cast<const UHDM::module_inst*>(inst))
        if (uhdm_net->Typespec() && uhdm_net->Typespec()->Actual_typespec())
            stamp_packed_attrs_from_def(w, std::string(mi->VpiDefName()), netname,
                                        uhdm_net->Typespec()->Actual_typespec());
    // A net declared as a packed array of a TYPEDEF'D STRUCT (`idma_pkg::
    // idma_busy_t [NumBEs-1:0] backend_busy_d`, iDMA's mp dist midend)
    // carries the packed_array_typespec itself as its elaborated typespec:
    // Elem_typespec is the struct, Ranges the outer dimension.  Neither
    // def-view match above fits that shape, so the net had no element
    // geometry and `backend_busy_d[i] = idma_busy_i[i]` in the comb loop
    // wrote ONE BIT per element (bit i of the array from bit 8*i of the
    // port): only element 0's low bit ever followed the input, and
    // `&backend_busy_q` -- the midend's busy output -- stuck at 0
    // (cheshire's idma_mp_midend_synth, formal `differs`).  Stamp the
    // geometry straight from the typespec.
    // The definition view (which module bodies are imported from) carries
    // such a net as a packed_array_net whose Ranges() hold the outer
    // dimension and whose Elements() hold the struct_net; the elaborated
    // view carries a logic_net with the packed_array_typespec.
    const UHDM::ref_typespec* net_rts = nullptr;
    if (auto ln0 = dynamic_cast<const UHDM::logic_net*>(uhdm_net)) net_rts = ln0->Typespec();
    if (!net_rts) net_rts = uhdm_net->Typespec();
    const UHDM::VectorOfrange* pa_ranges = nullptr;
    if (auto pan0 = dynamic_cast<const UHDM::packed_array_net*>(uhdm_net))
        pa_ranges = pan0->Ranges();
    else if (net_rts && net_rts->Actual_typespec())
        if (auto pts = dynamic_cast<const UHDM::packed_array_typespec*>(net_rts->Actual_typespec()))
            if (pts->Elem_typespec() && pts->Elem_typespec()->Actual_typespec())
                pa_ranges = pts->Ranges();
    if (w && !w->attributes.count(uid(RTLIL::escape_id("packed_elem_width"))) && pa_ranges) {
        {
            if (!pa_ranges->empty()) {
                auto r0 = (*pa_ranges)[0];
                RTLIL::SigSpec l = import_expression(r0->Left_expr());
                RTLIL::SigSpec r = import_expression(r0->Right_expr());
                if (l.is_fully_const() && r.is_fully_const()) {
                    int ol = l.as_const().as_int(), orr = r.as_const().as_int();
                    int outer = std::abs(ol - orr) + 1;
                    if (outer > 1 && w->width % outer == 0 && w->width / outer > 1) {
                        int ew = w->width / outer;
                        w->attributes[uid(RTLIL::escape_id("packed_elem_width"))] = RTLIL::Const(ew);
                        w->attributes[uid(RTLIL::escape_id("packed_outer_left"))] = RTLIL::Const(ol);
                        w->attributes[uid(RTLIL::escape_id("packed_outer_right"))] = RTLIL::Const(orr);
                        uhdm_trace("UHDM: packed array-of-struct net '%s': elem=%d outer=[%d:%d]\n",
                            netname.c_str(), ew, ol, orr);
                    }
                }
            }
        }
    }

    // Check if net is signed
    if (auto ref_typespec = uhdm_net->Typespec()) {
        uhdm_trace("UHDM: Checking signed attribute for net '%s'\n", netname.c_str());
        // Check if typespec indicates signed
        bool is_signed = false;
        const UHDM::typespec* actual_typespec = nullptr;
        
        if (ref_typespec->Actual_typespec()) {
            actual_typespec = ref_typespec->Actual_typespec();
            uhdm_trace("UHDM: Found Actual_typespec, UhdmType=%d\n", actual_typespec->UhdmType());
        }
        
        if (actual_typespec) {
            switch (actual_typespec->UhdmType()) {
                case uhdmlogic_typespec:
                    if (auto logic_ts = dynamic_cast<const UHDM::logic_typespec*>(actual_typespec)) {
                        is_signed = logic_ts->VpiSigned();
                        uhdm_trace("UHDM: logic_typespec VpiSigned=%d\n", is_signed);
                    }
                    break;
                case uhdmint_typespec:
                    if (auto ts = dynamic_cast<const UHDM::int_typespec*>(actual_typespec))
                        is_signed = ts->VpiSigned();
                    uhdm_trace("UHDM: int_typespec VpiSigned=%d\n", is_signed);
                    break;
                case uhdminteger_typespec:
                    if (auto ts = dynamic_cast<const UHDM::integer_typespec*>(actual_typespec))
                        is_signed = ts->VpiSigned();
                    uhdm_trace("UHDM: integer_typespec VpiSigned=%d\n", is_signed);
                    break;
                case uhdmbyte_typespec:
                    if (auto ts = dynamic_cast<const UHDM::byte_typespec*>(actual_typespec))
                        is_signed = ts->VpiSigned();
                    uhdm_trace("UHDM: byte_typespec VpiSigned=%d\n", is_signed);
                    break;
                case uhdmshort_int_typespec:
                    if (auto ts = dynamic_cast<const UHDM::short_int_typespec*>(actual_typespec))
                        is_signed = ts->VpiSigned();
                    uhdm_trace("UHDM: short_int_typespec VpiSigned=%d\n", is_signed);
                    break;
                case uhdmlong_int_typespec:
                    if (auto ts = dynamic_cast<const UHDM::long_int_typespec*>(actual_typespec))
                        is_signed = ts->VpiSigned();
                    uhdm_trace("UHDM: long_int_typespec VpiSigned=%d\n", is_signed);
                    break;
                case uhdmstruct_typespec:
                    // `struct packed signed {...}`: the whole vector is signed.
                    if (auto ts = dynamic_cast<const UHDM::struct_typespec*>(actual_typespec))
                        is_signed = ts->VpiSigned();
                    break;
                default:
                    // Other typespec types are not handled
                    uhdm_trace("UHDM: Unknown typespec type %d\n", actual_typespec->UhdmType());
                    break;
            }

            if (is_signed) {
                uhdm_trace("UHDM: Net '%s' is signed (from typespec), setting is_signed=true\n", netname.c_str());
                w->is_signed = true;
            }
        }
    }

    // Also check VpiSigned() directly on the net object itself
    // (Surelog may set signed on the net rather than the typespec)
    if (!w->is_signed && uhdm_net->VpiSigned()) {
        uhdm_trace("UHDM: Net '%s' is signed (from VpiSigned), setting is_signed=true\n", netname.c_str());
        w->is_signed = true;
    }
    
    // Import attributes (e.g., (* keep *), (* anyconst *))
    // SymbiYosys formal-verification attributes (`(* anyconst *)`,
    // `(* anyseq *)`, `(* allconst *)`, `(* allseq *)`) on a module-level
    // reg become attributes on the corresponding logic_net.  Lower them
    // to the matching RTLIL cell (`$anyconst`/`$anyseq`/`$allconst`/
    // `$allseq`) whose Y output drives the wire, matching what the
    // Verilog frontend does for `$anyconst()` & friends.  Without this,
    // the attribute lives only as metadata on the wire and the wire stays
    // undriven, so `opt` constant-folds it to `x` and all downstream
    // logic gets removed.
    bool net_has_formal_attr = false;
    if (auto net = any_cast<const UHDM::net*>(uhdm_net)) {
        if (net->Attributes()) {
            std::string formal_cell;
            for (auto attr : *net->Attributes()) {
                std::string n = std::string(attr->VpiName());
                if (n == "anyconst" || n == "anyseq" ||
                    n == "allconst" || n == "allseq") {
                    formal_cell = "$" + n;
                    net_has_formal_attr = true;
                    break;
                }
            }
            for (auto attr : *net->Attributes()) {
                std::string attr_name = std::string(attr->VpiName());
                if (attr_name.empty()) continue;
                if (net_has_formal_attr &&
                    (attr_name == "anyconst" || attr_name == "anyseq" ||
                     attr_name == "allconst" || attr_name == "allseq"))
                    continue;
                // Set the attribute value using import_attribute_value
                w->attributes[uid(RTLIL::escape_id(attr_name))] = import_attribute_value(attr);
                if (mode_debug)
                    uhdm_trace("UHDM: Added attribute '%s' to net '%s'\n", attr_name.c_str(), netname.c_str());
            }
            if (!formal_cell.empty()) {
                std::string cell_name = formal_cell + "$" +
                                        std::to_string(uhdm_id_design->twines().next_autoidx());
                RTLIL::Cell* cell = module->addCell(
                    RTLIL::escape_id(cell_name),
                    RTLIL::escape_id(formal_cell));
                cell->setParam(ID::WIDTH, RTLIL::Const(w->width));
                cell->setPort(ID::Y, RTLIL::SigSpec(w));
                add_src_attribute(cell->attributes, uhdm_net);
                // Yosys's Verilog frontend tags the cell with
                // `(* reg = "<varname>" *)` so the synthesized netlist
                // remembers the originating register.
                cell->attributes[uid(RTLIL::escape_id("reg"))] =
                    RTLIL::Const(netname);
                if (mode_debug)
                    uhdm_trace("UHDM: Created %s cell '%s' driving net '%s' (WIDTH=%d)\n",
                        formal_cell.c_str(), cell_name.c_str(),
                        netname.c_str(), w->width);
            }
        }
    }
    
    // Add wiretype attribute for struct types
    uhdm_trace("UHDM: Checking for struct type on net '%s' (UhdmType=%d)\n", netname.c_str(), uhdm_net->UhdmType());
    
    // Check if net has a typespec (works for both logic_net and regular net)
    const ref_typespec* ref_ts = nullptr;
    
    if (uhdm_net->UhdmType() == uhdmlogic_net) {
        auto logic_net = any_cast<const UHDM::logic_net*>(uhdm_net);
        ref_ts = logic_net->Typespec();
        uhdm_trace("UHDM: Net is a logic_net\n");
    } else if (uhdm_net->Typespec()) {
        // Regular net with typespec
        ref_ts = uhdm_net->Typespec();
        uhdm_trace("UHDM: Net has typespec\n");
    }
    
    if (ref_ts) {
        uhdm_trace("UHDM: Found ref_typespec for net '%s'\n", netname.c_str());
        if (auto actual_typespec = resolve_iface_port_typedef(ref_ts->Actual_typespec())) {
            uhdm_trace("UHDM: Found actual_typespec (UhdmType=%d) for net '%s'\n", actual_typespec->UhdmType(), netname.c_str());
            if (actual_typespec->UhdmType() == uhdmstruct_typespec) {
                uhdm_trace("UHDM: typespec is a struct_typespec\n");
                // Get the struct type name
                std::string type_name;
                if (!ref_ts->VpiName().empty()) {
                    type_name = ref_ts->VpiName();
                } else if (!actual_typespec->VpiName().empty()) {
                    type_name = actual_typespec->VpiName();
                }
                
                if (!type_name.empty()) {
                    w->attributes[uid(RTLIL::escape_id("wiretype"))] = RTLIL::escape_id(type_name);
                    uhdm_trace("UHDM: Added wiretype attribute '\\%s' to wire '%s'\n", type_name.c_str(), w->name.str().c_str());
                } else {
                    uhdm_trace("UHDM: Could not get type name for struct\n");
                }
            } else if (actual_typespec->UhdmType() == uhdmunion_typespec) {
                uhdm_trace("UHDM: typespec is a union_typespec\n");
                std::string type_name;
                if (!ref_ts->VpiName().empty())
                    type_name = std::string(ref_ts->VpiName());
                else if (!actual_typespec->VpiName().empty())
                    type_name = std::string(actual_typespec->VpiName());
                if (!type_name.empty()) {
                    w->attributes[uid(RTLIL::escape_id("wiretype"))] = RTLIL::escape_id(type_name);
                    uhdm_trace("UHDM: Added wiretype attribute '\\%s' to wire '%s'\n", type_name.c_str(), w->name.str().c_str());
                }
            } else if (actual_typespec->UhdmType() == uhdmlogic_typespec) {
                // For typedef'd logic types (e.g. "typedef logic [3:0] typename"),
                // the logic_typespec has a non-empty VpiName. Set wiretype attribute.
                auto logic_ts = dynamic_cast<const UHDM::logic_typespec*>(actual_typespec);
                if (logic_ts && !logic_ts->VpiName().empty()) {
                    std::string type_name = std::string(logic_ts->VpiName());
                    w->attributes[uid(RTLIL::escape_id("wiretype"))] = RTLIL::escape_id(type_name);
                    uhdm_trace("UHDM: Added wiretype attribute '\\%s' to logic net '%s'\n", type_name.c_str(), w->name.str().c_str());
                }
            } else if (actual_typespec->UhdmType() == uhdmenum_typespec) {
                uhdm_trace("UHDM: typespec is an enum_typespec\n");
                // Handle enum type attributes
                const UHDM::enum_typespec* enum_ts = any_cast<const UHDM::enum_typespec*>(actual_typespec);

                // Add wiretype attribute with the enum type name
                std::string type_name;
                if (!ref_ts->VpiName().empty()) {
                    type_name = ref_ts->VpiName();
                } else if (!enum_ts->VpiName().empty()) {
                    type_name = enum_ts->VpiName();
                }

                if (!type_name.empty()) {
                    w->attributes[uid(RTLIL::escape_id("wiretype"))] = RTLIL::escape_id(type_name);
                    uhdm_trace("UHDM: Added wiretype attribute '\\%s' to wire '%s'\n", type_name.c_str(), w->name.str().c_str());
                }
                
                // Add enum_type attribute (usually $enum0, $enum1, etc.)
                // For simplicity, we'll use a generated name based on the type name
                std::string enum_type_id = "$enum_" + type_name;
                w->attributes[uid(RTLIL::escape_id("enum_type"))] = RTLIL::Const(enum_type_id);
                
                // Add enum value attributes
                if (enum_ts->Enum_consts()) {
                    for (auto enum_const : *enum_ts->Enum_consts()) {
                        std::string const_name = std::string(enum_const->VpiName());
                        std::string const_value = std::string(enum_const->VpiValue());
                        
                        // Convert value to binary representation for attribute
                        int value = parse_vpi_value_to_int(const_value);
                        int width = get_width(uhdm_net, inst);
                        RTLIL::Const binary_val(value, width);
                        
                        // Create attribute name like enum_value_00, enum_value_01, etc.
                        std::string attr_name = "enum_value_";
                        for (int i = width - 1; i >= 0; i--) {
                            attr_name += (binary_val[i] == RTLIL::State::S1) ? '1' : '0';
                        }
                        
                        // Set the attribute value to the enum constant name
                        w->attributes[uid(RTLIL::escape_id(attr_name))] = RTLIL::Const("\\" + const_name);
                        uhdm_trace("UHDM: Added enum attribute %s = \\%s to wire '%s'\n", 
                            attr_name.c_str(), const_name.c_str(), w->name.str().c_str());
                    }
                }
            }
        }
    }
    
    // Handle net type
    int net_type = uhdm_net->VpiNetType();
    if (net_type == vpiReg) {
        // Yosys's Verilog frontend doesn't set `\reg` on register-typed
        // wires (it tags the driving cell with `(* reg = "<name>" *)`
        // instead).  Carrying a `\reg 1` attribute here makes some
        // downstream passes (notably `async2sync`) treat the wire
        // differently from gold, producing divergent equivalence
        // checks.  We retain the bookkeeping for instance-output-
        // driven and formal-attribute nets (where the original logic
        // explicitly opted out) but no longer add the attribute for
        // ordinary regs.
        (void)instance_output_driven_nets;
        (void)net_has_formal_attr;
    } else if (net_type == vpiWand) {
        w->set_bool_attribute(ID::wand);
    } else if (net_type == vpiWor) {
        w->set_bool_attribute(ID::wor);
    } else if (net_type == vpiSupply0 || net_type == vpiSupply1) {
        // supply0 / supply1 nets (LRM 6.6.6) carry a constant 0 / 1 driver of
        // supply strength; without it every reader saw an undriven net.
        module->connect(w, RTLIL::SigSpec(net_type == vpiSupply1 ? RTLIL::State::S1
                                                                 : RTLIL::State::S0,
                                          w->width));
    }
    
    // Store in maps
    wire_map[uhdm_net] = w;
    name_map[netname] = w;
}

// Import a continuous assignment
// A continuous assignment's connect must land in the module that OWNS the LHS
// wire.  Returns that module when all LHS wire chunks share a single owner that
// differs from `fallback` (this->module); otherwise returns `fallback`.
static RTLIL::Module* connect_target_module(RTLIL::Module* fallback,
                                            const RTLIL::SigSpec& lhs) {
    RTLIL::Module* owner = nullptr;
    for (auto &ch : lhs.chunks()) {
        if (!ch.wire) continue;
        if (owner == nullptr) owner = ch.wire->module;
        else if (owner != ch.wire->module) return fallback;  // mixed owners → don't redirect
    }
    return (owner && owner != fallback) ? owner : fallback;
}

// True when a net-declaration-assignment LHS is a real NET (wire, tri, wand,
// wor, ...), whose initializer is a continuous assignment.  `reg x = v;`
// reaches import_continuous_assign as a logic_net too, with vpiNetType vpiReg
// (and trireg keeps its value like a variable), so the net TYPE is the test.
static bool is_resolved_net_lhs(const UHDM::expr* lhs) {
    if (!lhs || lhs->UhdmType() != UHDM::uhdmlogic_net) return false;
    switch (static_cast<const UHDM::logic_net*>(lhs)->VpiNetType()) {
        case vpiWire: case vpiWand: case vpiWor: case vpiTri: case vpiTri0:
        case vpiTri1: case vpiTriAnd: case vpiTriOr: case vpiSupply0:
        case vpiSupply1: case vpiUwire:
            return true;
        default:
            return false;
    }
}

void UhdmImporter::import_continuous_assign(const cont_assign* uhdm_assign) {
    if (mode_debug)
        log("  Importing continuous assignment\n");
    
    // Check if this is a net declaration assignment (initialization)
    bool is_net_decl_assign = uhdm_assign->VpiNetDeclAssign();
    
    const expr* lhs_expr = uhdm_assign->Lhs();
    const expr* rhs_expr = uhdm_assign->Rhs();

    // VHDL `q <= d when rising_edge(clk) else q;` (GhdlVests ap_a_fg_a_01,
    // #2027) arrives as the continuous assignment `q = rising_edge(clk) ? d :
    // q`: the else HOLDS q, so it is a flop.  Imported as a value, the IEEE
    // rising_edge call has no meaning.
    if (module && is_vhdl_source(uhdm_assign) && lhs_expr && rhs_expr &&
        lhs_expr->UhdmType() == uhdmref_obj && rhs_expr->UhdmType() == uhdmoperation) {
        auto op = any_cast<const operation*>(rhs_expr);
        auto lref = any_cast<const ref_obj*>(lhs_expr);
        if (op->VpiOpType() == vpiConditionOp && op->Operands() && op->Operands()->size() == 3) {
            const any* c = (*op->Operands())[0];
            const any* t = (*op->Operands())[1];
            const any* e = (*op->Operands())[2];
            auto fc = dynamic_cast<const func_call*>(c);
            auto eref = dynamic_cast<const ref_obj*>(e);
            std::string fn = fc ? std::string(fc->VpiName()) : std::string();
            if (fc && (fn == "rising_edge" || fn == "falling_edge") &&
                (!fc->Function() || is_ieee_subprogram(fc->Function())) &&
                fc->Tf_call_args() && fc->Tf_call_args()->size() == 1 &&
                (*fc->Tf_call_args())[0]->UhdmType() == uhdmref_obj &&
                eref && lref->Actual_group() && eref->Actual_group() == lref->Actual_group()) {
                RTLIL::SigSpec clk = import_expression(any_cast<const expr*>((*fc->Tf_call_args())[0]));
                RTLIL::SigSpec q = import_expression(lhs_expr);
                RTLIL::SigSpec d = import_expression(any_cast<const expr*>(t));
                if (clk.size() == 1 && q.size() > 0 && d.size() > 0) {
                    if (d.size() < q.size()) d.extend_u0(q.size());
                    else if (d.size() > q.size()) d = d.extract(0, q.size());
                    RTLIL::Cell* ff = module->addDff(NEW_ID, clk, d, q, fn == "rising_edge");
                    add_src_attribute(ff->attributes, uhdm_assign);
                    return;
                }
            }
        }
    }

    // `child_inst.sig = <expr>` — a cross-module WRITE into a child instance.
    // Importing the LHS normally would take the XMR *read* path, which exposes
    // the child signal as an OUTPUT; the parent would then drive a cell output
    // and yosys rejects it ("Cell port ... is driving constant bits").
    // caliptra's caliptra_prim_assert_sec_cm.svh does this in every sparse-FSM
    // check: `assign HIER_.unused_assert_connected = 1'b1;`.
    if (lhs_expr && lhs_expr->UhdmType() == uhdmhier_path && module) {
        const hier_path* whp = any_cast<const hier_path*>(lhs_expr);
        if (whp->Path_elems() && whp->Path_elems()->size() >= 2) {
            auto& wpe = *whp->Path_elems();
            bool all_ref = true;
            for (auto* e : wpe)
                if (e->UhdmType() != uhdmref_obj) { all_ref = false; break; }
            if (all_ref) {
                std::string winst =
                    std::string(any_cast<const ref_obj*>(wpe[0])->VpiName());
                std::string wsig;
                for (size_t k = 1; k < wpe.size(); k++) {
                    if (k > 1) wsig += ".";
                    wsig += std::string(any_cast<const ref_obj*>(wpe[k])->VpiName());
                }
                // The child CELL does not exist yet — continuous assigns are
                // imported before instances — so defer, exactly as the XMR
                // read path does, and resolve once every cell is in place.
                //
                // An INTERFACE instance looks identical here (`iface.field =`
                // is also a hier_path of ref_objs), but it is NOT an XMR: the
                // importer flattens interface signals to `<iface>.<field>`
                // wires and the normal LHS path drives them.  Treating those
                // as XMR writes swallowed the assignment entirely — 15 iface
                // tests started diverging in co-sim.  Skip anything that names
                // a known interface instance.
                // Only a genuine child INSTANCE is an XMR.  If the leading
                // name resolves to a signal, this is a struct/interface member
                // write (`q.hi = …`, possibly with `q` declared in an outer
                // generate scope so the flat-name lookup below misses it) and
                // the normal LHS path must handle it — deferring such a write
                // and then failing to resolve it DROPPED the assignment
                // (nested_gen_struct_member).
                bool base_is_signal = false;
                if (auto bag = any_cast<const ref_obj*>(wpe[0])->Actual_group())
                    base_is_signal =
                        dynamic_cast<const UHDM::variables*>(bag) != nullptr ||
                        dynamic_cast<const UHDM::net*>(bag) != nullptr;
                // A GENERATE-SCOPE-relative path (`assign B.x = 0` inside
                // `Z.A.B.C`, yosys tests/simple/genblk_dive): the leading name
                // is a sibling/ancestor generate block, not a child instance.
                // Surelog binds the trailing ref_obj to the elaborated net,
                // whose full name lands in THIS module's flat wire namespace
                // (`\Z.A.B.x`); deferring it as an XMR write dropped the
                // assign (no such child cell ever appears).
                bool tail_is_local_wire = false;
                if (auto tag = any_cast<const ref_obj*>(wpe.back())->Actual_group()) {
                    std::string tfull;
                    if (auto tn = dynamic_cast<const UHDM::nets*>(tag)) tfull = std::string(tn->VpiFullName());
                    else if (auto tv = dynamic_cast<const UHDM::variables*>(tag)) tfull = std::string(tv->VpiFullName());
                    std::string mpfx = current_instance ? std::string(current_instance->VpiFullName()) + "." : "";
                    if (!tfull.empty() && !mpfx.empty() && tfull.compare(0, mpfx.size(), mpfx) == 0) {
                        std::string rel = tfull.substr(mpfx.size());
                        tail_is_local_wire = name_map.count(rel) ||
                                             module->wire(RTLIL::escape_id(rel)) != nullptr;
                    }
                }
                if (!winst.empty() && !wsig.empty() && !base_is_signal && !tail_is_local_wire &&
                    !iface_inst_vars_.count(winst) &&
                    !find_wire_in_scope(winst) &&
                    !module->wire(RTLIL::escape_id(winst)) &&
                    !module->wire(RTLIL::escape_id(winst + "." + wsig))) {
                    RTLIL::SigSpec wrhs = import_expression(rhs_expr);
                    if (wrhs.size() > 0) {
                        pending_xmr_writes_.push_back({module, winst, wsig, wrhs});
                        uhdm_trace("    XMR write %s.%s deferred\n",
                            winst.c_str(), wsig.c_str());
                        return;
                    }
                }
            }
        }
    }
    
    if (mode_debug && lhs_expr) {
        log("  LHS type: %s, VpiType: %d, NetDeclAssign: %d\n", 
            UHDM::UhdmName(lhs_expr->UhdmType()).c_str(), 
            lhs_expr->VpiType(),
            is_net_decl_assign);
    }
    
    // Log the current generate scope before importing expressions
    std::string current_gen_scope = get_current_gen_scope();
    if (!current_gen_scope.empty()) {
        uhdm_trace("    Importing cont_assign in generate scope: %s\n", current_gen_scope.c_str());
    }
    
    // Skip spurious continuous assignments from generate block wire initializations
    // These show up as assignments to module-level wires with '1 value
    if (lhs_expr && lhs_expr->UhdmType() == uhdmlogic_net &&
        rhs_expr && rhs_expr->UhdmType() == uhdmconstant) {
        const logic_net* net = any_cast<const logic_net*>(lhs_expr);
        const constant* konst = any_cast<const constant*>(rhs_expr);
        std::string net_name = std::string(net->VpiName());
        std::string rhs_val = std::string(konst->VpiValue());

        // Skip if this looks like a generate block initialization ('1)
        if (net_name == "x" && (rhs_val == "BIN:1" || rhs_val == "'1")) {
            log("  Skipping spurious assignment: %s = %s (from generate block)\n",
                net_name.c_str(), rhs_val.c_str());
            return;
        }
    }

    // Net-decl-assign on an unpacked array of structs with an
    // assignment-pattern RHS:
    //   `tl_h2d_t a[1:0] = '{8'h12, 8'h34};`
    // Surelog emits this as a `cont_assign` whose LHS is a single
    // `struct_net` named after the array and whose RHS is a
    // `vpiAssignmentPatternOp` with one operand per element.  The
    // import_expression LHS path then returns either empty or the
    // first element wire — neither of which writes the rest of the
    // array.  Drive each per-element wire directly here so reads of
    // `a[i].field` resolve to the right constant.  SV pattern order:
    // first operand drives the HIGH index, last operand the LOW.
    if (is_net_decl_assign && lhs_expr &&
        lhs_expr->UhdmType() == uhdmstruct_net &&
        rhs_expr && rhs_expr->UhdmType() == uhdmoperation) {
        auto op = any_cast<const UHDM::operation*>(rhs_expr);
        if (op && op->VpiOpType() == vpiAssignmentPatternOp && op->Operands()) {
            std::string nm = std::string(lhs_expr->VpiName());
            // Find the per-element wires created earlier.
            std::vector<RTLIL::Wire*> elems;
            int max_count = (int)op->Operands()->size();
            // Find contiguous `nm[i]` wires for any base index.
            // Try indices 0..N-1, then 1..N to cover [N-1:0] and [N:1].
            for (int base : {0, 1}) {
                std::vector<RTLIL::Wire*> tmp;
                for (int i = 0; i < max_count; i++) {
                    std::string en = nm + "[" + std::to_string(base + i) + "]";
                    if (auto w = module->wire(RTLIL::escape_id(en)))
                        tmp.push_back(w);
                    else
                        break;
                }
                if ((int)tmp.size() == max_count) { elems = tmp; break; }
            }
            if ((int)elems.size() == max_count) {
                int op_idx = 0;
                for (auto cell_any : *op->Operands()) {
                    if (auto ce = dynamic_cast<const UHDM::expr*>(cell_any)) {
                        RTLIL::SigSpec cs = import_expression(ce);
                        if (!cs.is_fully_const()) { op_idx++; continue; }
                        // First operand → HIGH index.
                        int wi = (max_count - 1) - op_idx;
                        if (wi < 0 || wi >= max_count) { op_idx++; continue; }
                        int elem_w = elems[wi]->width;
                        if (cs.size() < elem_w) cs.extend_u0(elem_w);
                        else if (cs.size() > elem_w) cs = cs.extract(0, elem_w);
                        module->connect(RTLIL::SigSpec(elems[wi]), cs);
                        if (mode_debug)
                            log("  Net-decl-assign array init: %s ← const\n",
                                elems[wi]->name.str().c_str());
                    }
                    op_idx++;
                }
                return;
            }
        }
    }
    
    log("  About to import LHS expression (type=%d, UhdmType=%s)\n", 
        lhs_expr ? lhs_expr->VpiType() : -1,
        lhs_expr ? UHDM::UhdmName(lhs_expr->UhdmType()).c_str() : "null");
    RTLIL::SigSpec lhs = import_expression(lhs_expr);
    // A single packed `struct_net` LHS (e.g. `my_struct s = '{word:125}`) is not
    // resolved by import_expression (only the unpacked array-of-structs path
    // above handles struct_net) — fall back to the same-named module wire so the
    // initializer actually drives it (PatternStruct).
    if (lhs.empty() && lhs_expr && lhs_expr->UhdmType() == uhdmstruct_net) {
        if (RTLIL::Wire *w = module->wire(RTLIL::escape_id(std::string(lhs_expr->VpiName()))))
            lhs = RTLIL::SigSpec(w);
    }
    // Set context width from LHS so arithmetic operations produce correctly-sized results
    // Per Verilog semantics, LHS width propagates into RHS expression evaluation
    expression_context_width = lhs.size();
    // Also thread the LHS struct/array typespec so a struct assignment pattern
    // sizes each field by its real (possibly unequal) member width.
    const UHDM::typespec* saved_ctx_ts = expression_context_typespec;
    if (lhs_expr) {
        const UHDM::ref_typespec* lrts = nullptr;
        if (auto a = lhs_expr->UhdmType() == uhdmref_obj
                         ? any_cast<const ref_obj*>(lhs_expr)->Actual_group()
                         : nullptr) {
            if (a->UhdmType() == uhdmlogic_net)
                lrts = any_cast<const logic_net*>(a)->Typespec();
            else if (a->UhdmType() == uhdmlogic_var)
                lrts = any_cast<const logic_var*>(a)->Typespec();
            else if (a->UhdmType() == uhdmstruct_net)
                lrts = any_cast<const struct_net*>(a)->Typespec();
            else if (a->UhdmType() == uhdmstruct_var)
                lrts = any_cast<const struct_var*>(a)->Typespec();
        }
        if (!lrts) lrts = lhs_expr->Typespec();
        if (lrts) expression_context_typespec = lrts->Actual_typespec();
        // A struct MEMBER target (`assign hw2reg.tpm_cap = '{…}`): the
        // member's own struct type, so a named / nested pattern packs by
        // member order and per-member width.
        if (!expression_context_typespec && lhs_expr->UhdmType() == uhdmhier_path)
            expression_context_typespec =
                hier_path_member_typespec(any_cast<const hier_path*>(lhs_expr));
    }
    RTLIL::SigSpec rhs = import_expression(rhs_expr);
    expression_context_typespec = saved_ctx_ts;
    expression_context_width = 0;
    rhs = reorder_whole_array_copy(lhs_expr, rhs_expr, rhs);
    
    log("  Continuous assignment: LHS size=%d, RHS size=%d, is_net_decl=%d\n", 
        lhs.size(), rhs.size(), is_net_decl_assign);
    if (lhs.size() > 0) {
        uhdm_trace("    LHS signal: %s\n", log_signal(lhs));
        // Check if this is a hierarchical assignment to blk[0].sub.x
        if (lhs_expr && lhs_expr->UhdmType() == uhdmhier_path) {
            const hier_path* hp = any_cast<const hier_path*>(lhs_expr);
            std::string path_name = std::string(hp->VpiName());
            uhdm_trace("    LHS is hier_path: %s\n", path_name.c_str());
        }
    }
    if (rhs.size() > 0 && rhs.is_fully_const()) {
        uhdm_trace("    RHS constant: %s\n", rhs.as_const().as_string().c_str());
    }
    
    // A zero-width LHS is a no-op assignment — e.g. `man.req.ctl = sub.req.ctl`
    // where the struct field has width 0 (CFG.BUS.CTL==0) or `sub.rsp.sts = '0`
    // with STS==0.  There is nothing to drive; skip it silently instead of
    // falling through to the connect logic (which throws on the empty vector).
    if (lhs.size() == 0) {
        if (mode_debug)
            uhdm_trace("    Zero-width LHS in continuous assignment (no-op) — skipping\n");
        return;
    }
    if (rhs.size() == 0) {
        log_warning("Empty RHS in continuous assignment (generate scope: %s)\n", current_gen_scope.c_str());
        if (rhs_expr) {
            log_warning("  RHS expr type: %s\n", UHDM::UhdmName(rhs_expr->UhdmType()).c_str());
        }
    }

    // Handle size mismatch
    if (lhs.size() != rhs.size()) {
        if (rhs.size() == 1) {
            // Extend single bit to match LHS width by replicating the bit
            // This handles unbased unsized literals like 'x, 'z, '0, '1 correctly
            // ... but ONLY for a fill literal.  A SIZED one-bit literal
            // (`1'bx`, `1'bz`, `1'b1`, or a parameter Surelog folded to one)
            // is an unsigned value that zero-extends: `assign o = 1'bx` on a
            // 32-bit `o` is `0…0x`, not 32 bits of x (read_verilog agrees;
            // sv-tests number_test_10..14).  A fill literal that reached
            // here is one import_constant could not size from the context.
            bool is_fill = false;
            if (rhs_expr && rhs_expr->UhdmType() == uhdmconstant)
                is_fill = any_cast<const constant*>(rhs_expr)->VpiSize() == -1;
            if (rhs.is_fully_const() && (is_fill || is_expr_signed(rhs_expr))) {
                RTLIL::State bit_val = rhs.as_const()[0];
                rhs = RTLIL::SigSpec(RTLIL::Const(bit_val, lhs.size()));
            } else if (rhs.is_fully_const()) {
                rhs.extend_u0(lhs.size(), false);
            } else if (rhs.is_wire() && rhs.as_wire()->is_signed) {
                // Non-constant single SIGNED bit: sign-extend by replicating
                // the bit (`wire signed inp` → `xn = {inp,inp,...}`).  Without
                // this it was zero-extended (SignedWire).
                rhs = RTLIL::SigSpec(rhs[0], lhs.size());
            } else {
                // For non-constant single bits, zero-extend (zeros in MSB, value in LSB)
                rhs = {RTLIL::SigSpec(RTLIL::State::S0, lhs.size() - 1), rhs};
            }
        } else if (rhs.size() < lhs.size() && is_stream_op(rhs_expr)) {
            // A streaming concatenation narrower than its target is LEFT-
            // justified: the stream fills the MSBs and the zero pad is on the
            // right (LRM 11.4.14.3; read_slang and upstream's own asserted
            // 00000003_00000002_00000001_00000000 agree).  It was zero-extended
            // like any other value, which put the stream in the LSBs
            // (sv-tests unpack_stream_pad).
            rhs = {rhs, RTLIL::SigSpec(RTLIL::State::S0, lhs.size() - rhs.size())};
        } else if (rhs.size() < lhs.size() && rhs.is_fully_const()) {
            // A CONSTANT stays a constant when widened.  Going through a
            // $pos cell made it a wire, so a net-declaration initialiser
            // narrower than its reg -- `reg [7:0] tag_reg = 7'd0, tag_next;`
            // (verilog-pcie pcie_us_axil_master) -- was no longer
            // "constant" below: instead of an \init attribute it became a
            // continuous `connect \tag_reg 8'0` that double-drove the flop,
            // which then folded to 0 (the completion TLP's tag was always 0:
            // 279 co-sim divergences, and a miter that passed vacuously on
            // the double driver).
            rhs.extend_u0(lhs.size(), rhs_expr && is_expr_signed(rhs_expr));
        } else if (rhs.size() < lhs.size()) {
            // Extend RHS to match LHS width; sign-extend if the RHS wire is signed
            log_debug("Extending RHS from %d to %d bits\n", rhs.size(), lhs.size());
            bool rhs_is_signed = rhs.is_wire() && rhs.as_wire()->is_signed;
            RTLIL::SigSpec extended = module->addWire(NEW_ID, lhs.size());
            module->addPos(NEW_ID, rhs, extended, rhs_is_signed);
            rhs = extended;
        } else {
            // Truncate RHS to match LHS width
            log_debug("Truncating RHS from %d to %d bits\n", rhs.size(), lhs.size());
            rhs = rhs.extract(0, lhs.size());
        }
    }
    
    if (is_net_decl_assign) {
        // Check if the RHS is a constant expression
        bool is_constant = rhs.is_fully_const();

        // SystemVerilog port default value: `input [3:0] delta = 10`.
        // Surelog emits this as a cont_assign with vpiNetDeclAssign:1 driving
        // the input port's wire to a constant inside the module body.  For
        // each instantiation that *does* connect the port, the constant must
        // not actually drive the wire (the parent's connection should win),
        // so we mirror what the Verilog frontend does: tag the input wire
        // with the `\defaultvalue` attribute and skip emitting any driver.
        // Yosys's hierarchy pass then substitutes the default at instance
        // sites whose port is left unconnected.
        if (is_constant && lhs.is_wire() && lhs.as_wire()->port_input) {
            RTLIL::Wire *w = lhs.as_wire();
            w->attributes[ID::defaultvalue] = rhs.as_const();
            if (mode_debug)
                log("  Set \\defaultvalue on input port '%s'\n", w->name.str().c_str());
            return;
        }

        // In a generate scope, a constant net declaration assignment (e.g. `reg x = -1`)
        // has no FF driver — the net is effectively a constant wire.  Use module->connect
        // so that constant propagation (opt_expr) can fold it away.
        // Outside generate scopes, use \init to avoid clobbering FF outputs (e.g. a reg
        // driven by an always @(posedge clk) block whose initial value is set by the decl).
        bool in_gen_scope = !gen_scope_stack.empty();

        if (is_constant && in_gen_scope && lhs.is_wire() &&
            gen_scope_proc_written.count(
                RTLIL::unescape_id(lhs.as_wire()->name).substr(
                    RTLIL::unescape_id(lhs.as_wire()->name).rfind('.') == std::string::npos
                        ? 0 : RTLIL::unescape_id(lhs.as_wire()->name).rfind('.') + 1))) {
            // ... UNLESS a process in the same generate scope drives it: then
            // this is a reg's initial value, exactly like the module-scope case
            // below, and a constant driver would delete the flop.
            lhs.as_wire()->attributes[ID::init] = rhs.as_const();
            if (mode_debug)
                log("  Set \\init on gen-scope reg '%s' (a process drives it)\n",
                    lhs.as_wire()->name.str().c_str());
        } else if (is_constant && in_gen_scope) {
            // Gen-scope net decl with constant RHS — treat as a plain constant driver
            module->connect(lhs, rhs);
            if (mode_debug)
                log("  Created constant driver for gen-scope net declaration '%s'\n",
                    lhs.is_wire() ? lhs.as_wire()->name.str().c_str() : "?");
        } else if (is_constant && is_resolved_net_lhs(lhs_expr)) {
            // A NET's declaration initializer is a CONTINUOUS assignment
            // (IEEE 1800-2017 10.3.1: `wire w = expr;` is shorthand for
            // `wire w; assign w = expr;`), not an initial value.  Treating
            // `wire [7:0] a = 8'b1101x001;` like `reg a = ...` stamped an
            // \init on the wire, and with the source's own
            // `assign a = 8'b1101x001;` beside it yosys's `check` aborted:
            // "Conflicting init values for signal 1'0 (\b [1] = 1'0 != 1'x)"
            // (every sv-tests equality_operator_sim_N template test, and
            // ivtest br_gh567 / br_gh568 / pr1990029).  read_slang and
            // read_verilog both lower it to a plain connect.
            RTLIL::Module* tgt = connect_target_module(module, lhs);
            tgt->connect(lhs, rhs);
            if (mode_debug)
                log("  Constant net declaration assignment -> continuous driver\n");
        } else if (is_constant) {
            // For reg/logic net declaration initializers (e.g. `reg x = -1`),
            // create a `sync always` process — exactly as the Verilog frontend
            // does for `reg x = val` with no always block.  This makes the
            // signal continuously available with its initial value for formal
            // verification and simulation.  We also set the \init attribute
            // so that FF synthesis tools see the correct reset value if this
            // net is also driven by an always @(posedge clk) block.
            if (lhs.is_wire()) {
                RTLIL::Wire *w = lhs.as_wire();
                w->attributes[ID::init] = rhs.as_const();
            }
            {
                RTLIL::Process *proc = module->addProcess(NEW_ID);
                add_src_attribute(proc->attributes, uhdm_assign);
                RTLIL::SyncRule *sync_always = new RTLIL::SyncRule();
                sync_always->type = RTLIL::SyncType::STa;
                sync_always->actions.push_back(RTLIL::SigSig(lhs, rhs));
                proc->syncs.push_back(sync_always);
                if (lhs.is_wire()) decl_init_sta_[lhs.as_wire()] = sync_always;
                if (mode_debug)
                    log("  Created sync-always process for module-level net declaration '%s'\n",
                        lhs.is_wire() ? lhs.as_wire()->name.str().c_str() : "?");
            }
        } else {
            // Non-constant expression in net declaration, treat as continuous assignment
            module->connect(lhs, rhs);

            if (mode_debug)
                log("  Created continuous assignment for net declaration with non-constant expression\n");
        }
    } else {
        // Regular continuous assignment.
        //
        // A continuous assignment must drive a wire in ITS OWN module.  Surelog's
        // elaborated model can attach a parent module's `assign` to a deeply
        // nested child instance's Cont_assigns() (rp32 SoC: the SoC top's
        // `assign tcb_cpu.req.lck/ndn = 1'b0` tie-offs surface in the
        // tcb_dev_uart_des `rx_des` instance).  The LHS then resolves — via the
        // global name_map — to the parent's wire (`\tcb_cpu.req`, owned by
        // r5p_mouse_soc_top), and connecting it into the child module produces a
        // cross-module SigChunk that aborts write_rtlil ("chunk_.wire->module ==
        // mod") and leaves the parent's bits undriven.  Route the connect to the
        // module that actually owns the LHS wire.
        RTLIL::Module* tgt = connect_target_module(module, lhs);
        tgt->connect(lhs, rhs);
    }
}

// Import a parameter
// A UhdmListener started on ONE module definition follows parent and
// reference links (VpiParent, Actual_group, Instance, ...) up to the design
// root and from there walks EVERY module, package and include record: each
// lookup below became a whole-design traversal.  reeval_stamped_param_assign
// runs one per stamped parameter of every instance, so the OpenTitan Egret
// top sat in otp_ctrl's param_assigns for over 20 minutes (slang elaborates
// the whole top in 27 s).  Pre-mark everything outside the definition as
// visited so the walk stays inside it.
void confine_listener_to_def(UHDM::UhdmListener& l, const UHDM::design* d,
                             const UHDM::any* def) {
    if (!d) return;
    auto& v = l.getVisited();
    v.insert(d);
    if (d->AllModules())
        for (auto m : *d->AllModules()) if (m != def) v.insert(m);
    if (d->TopModules())
        for (auto m : *d->TopModules()) if (m != def) v.insert(m);
    if (d->AllPackages())
        for (auto pk : *d->AllPackages()) if (pk != def) v.insert(pk);
    // The ELABORATED package copies (reached through enum / struct typespec
    // parents) and the include records are separate objects.
    if (d->TopPackages())
        for (auto pk : *d->TopPackages()) if (pk != def) v.insert(pk);
    if (d->Include_file_infos())
        for (auto inc : *d->Include_file_infos()) v.insert(inc);
    if (d->AllClasses())
        for (auto c : *d->AllClasses()) if (c != def) v.insert(c);
    if (d->AllInterfaces())
        for (auto i : *d->AllInterfaces()) if (i != def) v.insert(i);
    if (d->AllPrograms())
        for (auto pg : *d->AllPrograms()) if (pg != def) v.insert(pg);
    if (d->AllUdps())
        for (auto u : *d->AllUdps()) if (u != def) v.insert(u);
    // An ELABORATED scope's ancestors are not in any of those lists, and the
    // listener climbs to them through `Instance()` / `VpiInstance` pointers --
    // then walks the WHOLE enclosing design.  pulpissimo fc_subsystem's
    // hwpe_ctrl_regfile_latch scan for its loop variable `k` reached riscv
    // hwloop_regs' unrelated `k` that way, kept the variable live and emitted
    // `$0\k` in an always_latch that proc_dlatch then rejected (#1821).
    if (def)
        for (const UHDM::any* a = def->VpiParent(); a; a = a->VpiParent())
            v.insert(a);
}

// LRM 7.4.6 / 7.10.1: reading a dynamic array, queue or associative array
// at an index it does not hold returns the element type's DEFAULT value --
// 0 for a 2-state element, X for a 4-state one.  An array that is never
// allocated, assigned, pushed to or passed to a subroutine anywhere in its
// module holds no element at all, so EVERY read of it is such a read.
// Returns that default (sized to the element) for such an array, or an
// empty SigSpec when the array may hold elements -- the caller keeps its
// "Could not find wire" error then, since there is no model of a populated
// queue to read from (Icarus ivtest sv_darray_oob_vec2/4, sv_queue_oob_vec2/4).
RTLIL::SigSpec UhdmImporter::unpopulated_dyn_array_read(const UHDM::any* target) {
    auto av = dynamic_cast<const UHDM::array_var*>(target);
    if (!av) return RTLIL::SigSpec();
    const int at = av->VpiArrayType();
    if (at != vpiDynamicArray && at != vpiQueueArray && at != vpiAssocArray)
        return RTLIL::SigSpec();
    if (av->Expr()) return RTLIL::SigSpec();  // declaration initializer
    const std::string name(av->VpiName());
    if (name.empty() || src_lhs_names.count(name) || dyn_array_new_size.count(name))
        return RTLIL::SigSpec();
    // Module-level arrays only: a subroutine-local or formal array has a
    // caller that may fill it.
    const UHDM::any* owner = av->VpiParent();
    if (!owner || owner->UhdmType() != UHDM::uhdmmodule_inst) return RTLIL::SigSpec();
    auto cached = unpopulated_dyn_cache_.find(av);
    if (cached != unpopulated_dyn_cache_.end()) return cached->second;
    RTLIL::SigSpec& result = unpopulated_dyn_cache_[av];
    // Any method call on it (push_back, insert, delete, ...) or any mention as
    // a subroutine argument (an output / ref formal may fill it) counts as a
    // possible write.
    struct UseFinder : public UHDM::UhdmListener {
        std::string name;
        bool used = false;
        static std::string base(const UHDM::any* a) {
            if (!a) return "";
            std::string b(a->VpiName());
            size_t br = b.find('[');
            return br == std::string::npos ? b : b.substr(0, br);
        }
        void enterMethod_func_call(const UHDM::method_func_call* const o) override {
            if (base(o->Prefix()) == name) used = true;
            check_args(o->Tf_call_args());
        }
        void enterMethod_task_call(const UHDM::method_task_call* const o) override {
            if (base(o->Prefix()) == name) used = true;
            check_args(o->Tf_call_args());
        }
        void enterFunc_call(const UHDM::func_call* const o) override { check_args(o->Tf_call_args()); }
        void enterTask_call(const UHDM::task_call* const o) override { check_args(o->Tf_call_args()); }
        void check_args(const UHDM::VectorOfany* args) {
            if (!args) return;
            for (auto a : *args)
                if (a && a->UhdmType() == UHDM::uhdmref_obj && base(a) == name) used = true;
        }
    };
    UseFinder f;
    f.name = name;
    confine_listener_to_def(f, uhdm_design, owner);
    f.listenAny(owner);
    if (f.used) return result;
    const UHDM::any* elem = nullptr;
    if (auto rts = av->Typespec())
        if (auto ts = rts->Actual_typespec())
            if (auto ats = dynamic_cast<const UHDM::array_typespec*>(ts))
                if (ats->Elem_typespec()) elem = ats->Elem_typespec()->Actual_typespec();
    // Surelog may leave the array_typespec bare and type the element var
    // instead (`bit [7:0] d[]` -> a bit_var under the array_var).
    if (!elem && av->Variables() && !av->Variables()->empty())
        if (auto ev = dynamic_cast<const UHDM::expr*>(av->Variables()->at(0)))
            if (ev->Typespec()) elem = ev->Typespec()->Actual_typespec();
    if (!elem) return result;
    int w = get_width_from_typespec(elem, nullptr);
    if (w <= 0) return result;
    bool two_state = false;
    switch (elem->UhdmType()) {
        case UHDM::uhdmbit_typespec: case UHDM::uhdmint_typespec: case UHDM::uhdmbyte_typespec:
        case UHDM::uhdmshort_int_typespec: case UHDM::uhdmlong_int_typespec:
            two_state = true; break;
        default: break;
    }
    result = RTLIL::SigSpec(RTLIL::Const(two_state ? RTLIL::State::S0 : RTLIL::State::Sx, w));
    return result;
}

RTLIL::SigSpec UhdmImporter::reeval_stamped_param_assign(const UHDM::param_assign* pa) {
    // The elaborated Rhs is a value-carrying var STAMP whose element values
    // Surelog clones as garbage (fpnew_top: 4 of the 5 FmtUnitTypes stamps
    // are all-zeros).  Recover the DEF-side original expression
    // (`Implementation.UnitTypes[opgrp]`), seed the genvar values from the
    // enclosing elaborated generate scope, and evaluate it in the PARENT
    // instance's context.
    if (!pa || !pa->Lhs()) return RTLIL::SigSpec();
    std::string pname = std::string(pa->Lhs()->VpiName());
    if (pname.empty()) return RTLIL::SigSpec();

    // Direct MODULE-localparam shape (no gen scope): the assign hangs on the
    // module_inst itself.  Re-derive from the AllModules def's same-named
    // param_assign, evaluated with the current module's already-imported
    // parameter values — fpnew_cast_multi's SUPER_FORMAT/INT_EXP_WIDTH chain
    // is stamped garbage in every lane paramod, and the gen-scope walk below
    // never matched a plain localparam.
    if (auto pmi = dynamic_cast<const UHDM::module_inst*>(pa->VpiParent())) {
        // Only for an ALL-ZERO stamped constant (the ExprEval-gave-up
        // signature this path was built for) — re-deriving OTHER stamp shapes
        // through this path regressed pmp_data_if (54 co-sim divergences):
        // the older narrow/var-stamp suspicions must keep using the
        // gen-scope machinery below.
        bool zero_stamp = false;
        if (auto rc = dynamic_cast<const UHDM::constant*>(pa->Rhs())) {
            RTLIL::SigSpec cz = import_constant(rc);
            zero_stamp = cz.is_fully_const() && cz.size() > 0 &&
                         cz.as_const().is_fully_zero();
        }
        if (!zero_stamp) goto genscope_path;
        std::string dn = std::string(pmi->VpiDefName());
        const UHDM::module_inst* def = nullptr;
        if (uhdm_design && uhdm_design->AllModules())
            for (auto m : *uhdm_design->AllModules())
                if (std::string(m->VpiDefName()) == dn) { def = m; break; }
        if (def && def != pmi && def->Param_assigns()) {
            for (auto dpa : *def->Param_assigns()) {
                auto lp = dynamic_cast<const UHDM::parameter*>(dpa->Lhs());
                if (!lp || std::string(lp->VpiName()) != pname) continue;
                if (!dpa->Rhs()) break;
                auto rut2 = dpa->Rhs()->UhdmType();
                // A constant def RHS is the same stamp; var stamps carry the
                // same cloned garbage — only a COMPUTED def expr gains.
                if (rut2 == uhdmconstant || rut2 == uhdmpacked_array_var ||
                    rut2 == uhdmstruct_var)
                    break;
                // `SUPER_FORMAT.exp_bits`-shape def RHS: slice the member out
                // of the module's ALREADY re-derived parameter value —
                // import_hier_path would resolve the parameter through its
                // stale def-side stamp instead.
                if (rut2 == uhdmhier_path) {
                    auto hp2 = dynamic_cast<const UHDM::hier_path*>(dpa->Rhs());
                    if (hp2 && hp2->Path_elems() &&
                        hp2->Path_elems()->size() >= 2 &&
                        (*hp2->Path_elems())[0]->UhdmType() == uhdmref_obj) {
                        auto br = any_cast<const UHDM::ref_obj*>(
                            (*hp2->Path_elems())[0]);
                        RTLIL::IdString bid =
                            uid(RTLIL::escape_id(std::string(br->VpiName())));
                        bool all_ref2 = true;
                        std::string mp2;
                        for (size_t t = 1; t < hp2->Path_elems()->size(); t++) {
                            if ((*hp2->Path_elems())[t]->UhdmType() !=
                                uhdmref_obj) { all_ref2 = false; break; }
                            if (t > 1) mp2 += ".";
                            mp2 += std::string(
                                (*hp2->Path_elems())[t]->VpiName());
                        }
                        if (all_ref2 && module &&
                            module->parameter_default_values.count(bid)) {
                            const UHDM::typespec* bts2 = nullptr;
                            if (auto pr = dynamic_cast<const UHDM::parameter*>(
                                    br->Actual_group()))
                                if (pr->Typespec())
                                    bts2 = pr->Typespec()->Actual_typespec();
                            // The def-side ref often has no Actual_group —
                            // find the base parameter by NAME in the def.
                            if (!bts2 && def->Parameters()) {
                                std::string bn2 = std::string(br->VpiName());
                                for (auto dp0 : *def->Parameters())
                                    if (std::string(dp0->VpiName()) == bn2) {
                                        if (auto pr2 = dynamic_cast<
                                                const UHDM::parameter*>(dp0))
                                            if (pr2->Typespec())
                                                bts2 = pr2->Typespec()
                                                    ->Actual_typespec();
                                        break;
                                    }
                            }
                            int mo = 0, mw2 = 0;
                            bool cok2 = bts2 && calculate_struct_member_offset(
                                    bts2, mp2, pmi, mo, mw2);
                            if (cok2 && mw2 > 0) {
                                RTLIL::Const bv =
                                    module->parameter_default_values.at(bid);
                                if (mo >= 0 && mo + mw2 <= bv.size()) {
                                    RTLIL::Const mv = bv.extract(mo, mw2);
                                    uhdm_trace("UHDM: re-evaluated stamped param '%s'"
                                        " from module param field %s\n",
                                        pname.c_str(),
                                        mv.as_string().c_str());
                                    return RTLIL::SigSpec(mv);
                                }
                            }
                        }
                    }
                }
                bool saved_fcf2 = force_const_fold;
                force_const_fold = true;
                int saved_ctx2 = expression_context_width;
                expression_context_width = 0;
                RTLIL::SigSpec v2 = import_expression(
                    dynamic_cast<const UHDM::expr*>(dpa->Rhs()));
                expression_context_width = saved_ctx2;
                force_const_fold = saved_fcf2;
                if (v2.is_fully_const() && v2.is_fully_def() && v2.size() > 0) {
                    uhdm_trace("UHDM: re-evaluated stamped param '%s' from module def expr: %s\n",
                        pname.c_str(), v2.as_const().as_string().c_str());
                    return v2;
                }
                break;
            }
        }
    }

genscope_path:;
    const UHDM::gen_scope* gs = nullptr;
    const UHDM::module_inst* parent_mi = nullptr;
    const UHDM::any* p = pa->VpiParent();
    for (int hops = 0; p && hops < 6; hops++) {
        if (!gs) gs = dynamic_cast<const UHDM::gen_scope*>(p);
        else if (auto mi2 = dynamic_cast<const UHDM::module_inst*>(p)) {
            parent_mi = mi2;
            break;
        }
        p = p->VpiParent();
    }
    if (!gs || !parent_mi || !uhdm_design || !uhdm_design->AllModules())
        return RTLIL::SigSpec();

    // The gen_scope's VpiName is empty — take the last segment of its
    // FullName (`...gen_operation_groups[0]`) and strip the index.
    std::string sname = std::string(gs->VpiName());
    if (sname.empty()) {
        std::string fn = std::string(gs->VpiFullName());
        size_t dot = fn.rfind('.');
        sname = (dot == std::string::npos) ? fn : fn.substr(dot + 1);
    }
    size_t br = sname.find('[');
    std::string sbase = (br == std::string::npos) ? sname : sname.substr(0, br);
    if (sbase.empty()) return RTLIL::SigSpec();

    // Definition by name: one AllModules index for the whole import (this
    // runs once per stamped parameter of every generate-scope instance).
    if (all_modules_by_defname_.empty())
        for (auto m : *uhdm_design->AllModules())
            all_modules_by_defname_.emplace(std::string(m->VpiDefName()), m);
    const UHDM::module_inst* def = nullptr;
    {
        auto dmi = all_modules_by_defname_.find(std::string(parent_mi->VpiDefName()));
        if (dmi != all_modules_by_defname_.end()) def = dmi->second;
    }
    if (!def || def == parent_mi) return RTLIL::SigSpec();

    // Every param_assign of the definition, collected ONCE per definition
    // (Egret's otp_ctrl asks for dozens of distinct stamped parameters of the
    // same definition); the suffix match then scans that list.
    // Indexed by the last two segments of the parameter's full name
    // (`<scope>.<param>`), keeping the FIRST occurrence in listener order —
    // the same answer the former linear suffix scan returned, which copied
    // every parameter's full name on every call (quadratic on large tops).
    auto dit = stamped_pa_def_index_.find(def);
    if (dit == stamped_pa_def_index_.end()) {
        std::vector<const UHDM::param_assign*> all;
        // Direct structural walk of the definition: its own param_assigns and
        // those of its (nested) generate scopes.  A UhdmListener walk here
        // followed references out of the definition and visited the WHOLE
        // design (~790k param_assigns on Dragonfly, 8 s per definition).
        std::function<void(const UHDM::VectorOfparam_assign*)> take =
            [&](const UHDM::VectorOfparam_assign* v) {
                if (v) for (auto o : *v) if (o->Lhs()) all.push_back(o);
            };
        std::function<void(const UHDM::VectorOfgen_scope_array*)> walk_gsa =
            [&](const UHDM::VectorOfgen_scope_array* v) {
                if (!v) return;
                for (auto ga : *v) {
                    if (!ga->Gen_scopes()) continue;
                    for (auto gsc : *ga->Gen_scopes()) {
                        take(gsc->Param_assigns());
                        walk_gsa(gsc->Gen_scope_arrays());
                    }
                }
            };
        take(def->Param_assigns());
        walk_gsa(def->Gen_scope_arrays());
        std::unordered_map<std::string, const UHDM::param_assign*> idx;
        for (auto o : all) {
            auto lp = dynamic_cast<const UHDM::parameter*>(o->Lhs());
            if (!lp) continue;
            std::string_view fn = lp->VpiFullName();
            size_t d1 = fn.rfind('.');
            if (d1 == std::string_view::npos || d1 == 0) continue;
            size_t d2 = fn.rfind('.', d1 - 1);
            // The suffix match required a '.' before <scope>.
            if (d2 == std::string_view::npos) continue;
            idx.emplace(std::string(fn.substr(d2 + 1)), o);
        }
        dit = stamped_pa_def_index_.emplace(def, std::move(idx)).first;
    }
    struct { const UHDM::param_assign* found = nullptr; } pf;
    {
        auto hit = dit->second.find(sbase + "." + pname);
        if (hit != dit->second.end()) pf.found = hit->second;
    }
    if (!pf.found || !pf.found->Rhs()) return RTLIL::SigSpec();
    auto rut = pf.found->Rhs()->UhdmType();
    if (rut == uhdmpacked_array_var || rut == uhdmstruct_var)
        return RTLIL::SigSpec();    // def side is a stamp too — no gain

    // Genvar / scope-localparam values (opgrp = N) for the loop-var
    // substitution machinery.
    auto saved_lv = loop_values;
    if (gs->Parameters()) {
        for (auto sp : *gs->Parameters()) {
            auto spp = dynamic_cast<const UHDM::parameter*>(sp);
            if (!spp) continue;
            std::string v = std::string(spp->VpiValue());
            long long iv = 0;
            bool ok = false;
            try {
                if (v.rfind("UINT:", 0) == 0) { iv = std::stoll(v.substr(5)); ok = true; }
                else if (v.rfind("INT:", 0) == 0) { iv = std::stoll(v.substr(4)); ok = true; }
            } catch (...) { ok = false; }
            if (ok) loop_values[std::string(spp->VpiName())] = (int)iv;
        }
    }
    auto saved_inst = current_instance;
    current_instance = parent_mi;
    bool saved_fcf = force_const_fold;
    force_const_fold = true;
    int saved_ctx = expression_context_width;
    expression_context_width = 0;

    RTLIL::SigSpec v;
    // Direct resolution for the common shape: the def Rhs is a hier_path
    // whose base is a struct parameter of the PARENT
    // (`Implementation.UnitTypes[opgrp]`).  Get the parent parameter's full
    // value (its own param_assign Rhs — the value-carrying struct_var stamp
    // there assembles correctly from typespec-member annotations) and slice
    // the member with calculate_struct_member_offset.
    if (auto hp = dynamic_cast<const UHDM::hier_path*>(pf.found->Rhs())) {
        if (hp->Path_elems() && hp->Path_elems()->size() >= 2) {
            auto& pe = *hp->Path_elems();
            std::string bn = std::string(pe[0]->VpiName());
            const UHDM::parameter* bp = nullptr;
            const UHDM::expr* bval_expr = nullptr;
            if (parent_mi->Parameters())
                for (auto pp : *parent_mi->Parameters())
                    if (std::string(pp->VpiName()) == bn) {
                        bp = dynamic_cast<const UHDM::parameter*>(pp);
                        break;
                    }
            if (parent_mi->Param_assigns())
                for (auto ppa : *parent_mi->Param_assigns())
                    if (ppa->Lhs() &&
                        std::string(ppa->Lhs()->VpiName()) == bn && ppa->Rhs()) {
                        bval_expr = dynamic_cast<const UHDM::expr*>(ppa->Rhs());
                        break;
                    }
            // PACKAGE parameter base (`q2::IMPL.UnitTypes[grp]`): the ref
            // may be UNBOUND (no Actual at all) — resolve `pkg::name` through
            // the design's packages by name.
            if (!bp) {
                if (auto r0 = dynamic_cast<const UHDM::ref_obj*>(pe[0]))
                    bp = dynamic_cast<const UHDM::parameter*>(r0->Actual_group());
                if (!bp && bn.find("::") != std::string::npos) {
                    std::string pkg = bn.substr(0, bn.find("::"));
                    std::string pnm = bn.substr(bn.find("::") + 2);
                    auto scan_pkgs = [&](UHDM::VectorOfpackage* pkgs) {
                        if (!pkgs || bp) return;
                        for (auto pk : *pkgs) {
                            std::string kn = std::string(pk->VpiName());
                            if (kn != pkg && kn != pkg + "::") continue;
                            if (pk->Parameters())
                                for (auto pp : *pk->Parameters()) {
                                    std::string ppn = std::string(pp->VpiName());
                                    if (ppn == pnm || ppn == bn) {
                                        bp = dynamic_cast<const UHDM::parameter*>(pp);
                                        break;
                                    }
                                }
                            if (bp && pk->Param_assigns())
                                for (auto ppa : *pk->Param_assigns()) {
                                    std::string ln = ppa->Lhs()
                                        ? std::string(ppa->Lhs()->VpiName())
                                        : std::string();
                                    if ((ln == pnm || ln == bn) && ppa->Rhs()) {
                                        bval_expr =
                                            dynamic_cast<const UHDM::expr*>(
                                                ppa->Rhs());
                                        break;
                                    }
                                }
                            if (bp) break;
                        }
                    };
                    scan_pkgs(uhdm_design->TopPackages());
                    scan_pkgs(uhdm_design->AllPackages());
                }
                if (bp) {
                    bval_expr = dynamic_cast<const UHDM::expr*>(bp->Expr());
                    if (!bval_expr) {
                        if (auto psc = dynamic_cast<const UHDM::scope*>(
                                bp->VpiParent())) {
                            if (psc->Param_assigns())
                                for (auto ppa : *psc->Param_assigns())
                                    if (ppa->Lhs() &&
                                        std::string(ppa->Lhs()->VpiName()) ==
                                            std::string(bp->VpiName()) &&
                                        ppa->Rhs()) {
                                        bval_expr =
                                            dynamic_cast<const UHDM::expr*>(
                                                ppa->Rhs());
                                        break;
                                    }
                        }
                    }
                }
            }
            const UHDM::typespec* bts =
                (bp && bp->Typespec()) ? bp->Typespec()->Actual_typespec()
                                       : nullptr;
            if (bp && bval_expr && bts) {
                // Size the pattern to the full struct width — without the
                // context the assignment-pattern import sized q2::IMPL to
                // just one member's bits.
                int btw = get_width_from_typespec(bts, parent_mi);
                if (btw > 0) expression_context_width = btw;
                RTLIL::SigSpec bv = import_expression(bval_expr);
                expression_context_width = 0;
                if (btw > 0 && bv.is_fully_const() && bv.size() != btw) {
                    RTLIL::Const bc = bv.as_const();
                    bc.resize(btw, RTLIL::State::S0);
                    bv = RTLIL::SigSpec(bc);
                }
                if (bv.is_fully_const() && bv.size() > 0) {
                    // Member path with loop-var-substituted indices
                    // (`UnitTypes[opgrp]` -> `UnitTypes[0]`).
                    std::string mpath;
                    bool mp_ok = true;
                    for (size_t i = 1; i < pe.size() && mp_ok; i++) {
                        if (i > 1) mpath += ".";
                        mpath += std::string(pe[i]->VpiName());
                        if (auto bs =
                                dynamic_cast<const UHDM::bit_select*>(pe[i])) {
                            long long iv = -1;
                            if (bs->VpiIndex()) {
                                std::string in2(bs->VpiIndex()->VpiName());
                                if (!in2.empty() && loop_values.count(in2))
                                    iv = loop_values.at(in2);
                                else {
                                    RTLIL::SigSpec ix = import_expression(
                                        any_cast<const UHDM::expr*>(
                                            bs->VpiIndex()));
                                    if (ix.is_fully_const())
                                        iv = ix.as_const().as_int();
                                    else
                                        mp_ok = false;
                                }
                            }
                            if (mp_ok && iv >= 0)
                                mpath += "[" + std::to_string(iv) + "]";
                        }
                    }
                    int off = 0, w = 0;
                    bool cok = mp_ok &&
                        calculate_struct_member_offset(bts, mpath, parent_mi,
                                                       off, w);
                    if (cok && w > 0 && off >= 0 && off + w <= bv.size())
                        v = bv.extract(off, w);
                }
            }
        }
    }
    if (v.empty())
        v = import_expression(any_cast<const UHDM::expr*>(pf.found->Rhs()));

    expression_context_width = saved_ctx;
    force_const_fold = saved_fcf;
    current_instance = saved_inst;
    loop_values = saved_lv;
    if (v.is_fully_const() && v.is_fully_def() && v.size() > 0) {
        uhdm_trace("UHDM: re-evaluated stamped param '%s' from def-side expr: %s\n",
            pname.c_str(), v.as_const().as_string().c_str());
        return v;
    }
    return RTLIL::SigSpec();
}

// A MULTI-dim unpacked table built by a constant FUNCTION
// (`localparam perm_lists_t PERMUTATIONS = get_permutations(PermuteKey)`,
// `int unsigned [R][W]`; common_cells sub_per_hash / hash_block / cb_filter).
// The compile-time evaluator stores a multi-dim unpacked local row-major with
// element `lo` at the LSB, but a module-level unpacked parameter -- the layout
// every select of it reads, and the one a '{...} literal produces -- reverses
// each ASCENDING dimension (element 0 of `[N]` at the MSB).  Taken as is,
// every PERMUTATIONS[r][i] read the mirrored entry and the hash wired the
// wrong input bits.  Identity for anything that is not such a table.
RTLIL::Const UhdmImporter::relayout_function_unpacked_table(const UHDM::any* param_obj,
        const UHDM::any* rhs, const RTLIL::Const& value, const std::string& param_name) {
    auto po = dynamic_cast<const UHDM::parameter*>(param_obj);
    if (!rhs || rhs->UhdmType() != uhdmfunc_call || !po || !po->Typespec() ||
        !po->Typespec()->Actual_typespec())
        return value;
    std::vector<std::pair<int, int>> pdims;   // (size, ascending)
    const UHDM::typespec* ts = po->Typespec()->Actual_typespec();
    while (ts && ts->UhdmType() == uhdmarray_typespec) {
        auto at = any_cast<const UHDM::array_typespec*>(ts);
        if (!at->Ranges() || at->Ranges()->empty()) return value;
        for (auto rg : *at->Ranges()) {
            RTLIL::SigSpec l = import_expression(rg->Left_expr());
            RTLIL::SigSpec r = import_expression(rg->Right_expr());
            if (!l.is_fully_const() || !r.is_fully_const()) return value;
            int li = l.as_const().as_int(), ri = r.as_const().as_int();
            pdims.push_back({std::abs(li - ri) + 1, li < ri ? 1 : 0});
        }
        ts = at->Elem_typespec() ? at->Elem_typespec()->Actual_typespec() : nullptr;
    }
    long long nel = 1;
    for (auto& d : pdims) nel *= d.first;
    if (pdims.size() < 2 || nel <= 0 || value.size() % nel != 0) return value;
    int ew = value.size() / (int)nel;
    std::vector<RTLIL::State> out(value.size(), RTLIL::State::S0);
    std::vector<int> off(pdims.size(), 0);
    for (long long f = 0; f < nel; f++) {
        // f: the evaluator's flat index (row-major, offsets from lo)
        long long rem = f;
        for (int k = (int)pdims.size() - 1; k >= 0; k--) {
            off[k] = (int)(rem % pdims[k].first);
            rem /= pdims[k].first;
        }
        long long pos = 0;
        for (size_t k = 0; k < pdims.size(); k++) {
            int pk = pdims[k].second ? pdims[k].first - 1 - off[k] : off[k];
            pos = pos * pdims[k].first + pk;
        }
        for (int b = 0; b < ew; b++)
            out[pos * ew + b] = value[f * ew + b];
    }
    uhdm_trace("UHDM: Parameter '%s': function-built %zu-dim unpacked table re-laid "
        "out to the module element order\n", param_name.c_str(), pdims.size());
    return RTLIL::Const(out);
}

void UhdmImporter::import_parameter(const any* uhdm_param) {
    if (!uhdm_param) return;
    
    std::string param_name = std::string(uhdm_param->VpiName());
    
    if (param_name.empty()) {
        log_warning("UHDM: Parameter has empty name, skipping\n");
        return;
    }
    
    if (mode_debug)
        log("  Importing parameter: %s\n", param_name.c_str());
    
    // Get the parameter value
    RTLIL::Const param_value;
    bool has_value = false;
    
    // Try to cast to parameter object
    if (auto param_obj = dynamic_cast<const UHDM::parameter*>(uhdm_param)) {
        // The value is usually on Expr(), but for an OVERRIDDEN parameter it can
        // live on the enclosing instance's param_assign RHS instead (e.g.
        // tcb_dev_gpio's SYS_DAT = sub.CFG.BUS.DAT, whose parameter Expr() is
        // null) — fall back to it so the value isn't lost as X.
        const UHDM::expr* expr = param_obj->Expr();
        if (!expr && current_instance && current_instance->Param_assigns())
            for (auto pa : *current_instance->Param_assigns())
                if (auto l = dynamic_cast<const UHDM::parameter*>(pa->Lhs()))
                    if (std::string(l->VpiName()) == param_name) {
                        expr = dynamic_cast<const UHDM::expr*>(pa->Rhs());
                        break;
                    }
        // Check if parameter has an expression (its value)
        if (expr) {
            // A parameter's value is by definition compile-time constant, so
            // fold arithmetic over it here.  import_operation otherwise only
            // folds inside loop/function/generate/dynports contexts, which
            // left `parameter int DEPTH = 1 << $bits(some_type_param)`
            // unfolded — reported "non-constant value" and defaulted to 0,
            // which then collapsed every range built from it (CVA6
            // hpdcache_mem_resp_demux's `rt_t = resp_id_t [DEPTH-1:0]`).
            bool saved_fcf = force_const_fold;
            force_const_fold = true;
            // An OVERRIDE actual (`.IdWidth($bits(id_t))`) is written in the
            // instantiating parent's scope: tell the `$bits` importer which
            // child is being parameterised so it resolves the name there.
            const UHDM::module_inst* saved_oc3 = override_eval_child_;
            if (current_instance && param_assign_is_override(current_instance, param_name, expr))
                override_eval_child_ = current_instance;
            int saved_pctx = expression_context_width;
            expression_context_width = typed_param_context_width(param_obj, expr);
            RTLIL::SigSpec value_spec = import_expression(expr);
            expression_context_width = saved_pctx;
            override_eval_child_ = saved_oc3;
            force_const_fold = saved_fcf;
            // `'1` unbased-unsized fill RHS: import_constant returns a single
            // S1 bit (VpiSize -1); a wider-typed parameter must REPLICATE it.
            // fpnew_cast_multi's `FpFmtConfig = '1` stored as 1 and
            // super_format() saw one enabled format.
            if (value_spec.size() == 1 && value_spec.is_fully_ones()) {
                if (auto ce = dynamic_cast<const UHDM::constant*>(expr)) {
                    if (ce->VpiSize() == -1) {
                        int pw = 0;
                        if (param_obj->Typespec() &&
                            param_obj->Typespec()->Actual_typespec())
                            pw = get_width_from_typespec(
                                param_obj->Typespec()->Actual_typespec(),
                                current_instance);
                        if (pw > 1)
                            value_spec = RTLIL::SigSpec(
                                RTLIL::Const(RTLIL::State::S1, pw));
                    }
                }
            }
            if (value_spec.is_fully_const()) {
                RTLIL::Const cv = value_spec.as_const();
                if (int_atom_param_resize(param_obj, expr, cv)) value_spec = cv;
            }
            // import_expression of an interface struct-parameter field hier_path
            // yields a fully-X constant (is_fully_const() is TRUE for X), so test
            // is_fully_def() and resolve via the interface instead.
            std::string iface_val;
            if (!value_spec.is_fully_def() && expr->UhdmType() == uhdmhier_path) {
                // Prefer the parameter's own Surelog-resolved VpiValue (e.g.
                // SYS_DAT -> "UINT:32"); fall back to walking the interface.
                std::string vv = std::string(param_obj->VpiValue());
                if (!vv.empty())
                    iface_val = std::to_string(parse_vpi_value_to_int(vv));
                else
                    iface_val = eval_iface_param_field(
                        any_cast<const UHDM::hier_path*>(expr), current_instance);
            }
            if (!iface_val.empty()) {
                // Interface struct-parameter field (`sub.CFG.BUS.DAT`): resolve so
                // the specialized def's body uses the right value (not X), matching
                // the $paramod name (degu SoC tcb_dev_gpio SYS_DAT).
                param_value = RTLIL::Const(std::stoi(iface_val), 32);
                has_value = true;
                uhdm_trace("UHDM: Parameter '%s' = %s (interface param field)\n",
                    param_name.c_str(), iface_val.c_str());
            } else if (value_spec.is_fully_const()) {
                param_value = value_spec.as_const();
                param_value = relayout_function_unpacked_table(param_obj, expr, param_value, param_name);
                has_value = true;
                uhdm_trace("UHDM: Parameter '%s' has value: %s\n", param_name.c_str(),
                    param_value.as_string().c_str());
            } else {
                log_warning("UHDM: Parameter '%s' has non-constant value, defaulting to 0\n",
                           param_name.c_str());
                param_value = RTLIL::Const(0, 32);
                has_value = true;
            }
        } else {
            uhdm_trace("UHDM: Parameter '%s' has no expression, defaulting to 0\n", param_name.c_str());
            param_value = RTLIL::Const(0, 32);
            has_value = true;
        }
    }
    
    if (has_value) {
        // Add parameter to module
        RTLIL::IdString param_id = uid(RTLIL::escape_id(param_name));
        // Only make non-localparam parameters externally visible
        if (auto param_obj_check = dynamic_cast<const UHDM::parameter*>(uhdm_param)) {
            if (!param_obj_check->VpiLocalParam()) {
                module->avail_parameters(param_id);
            }
        } else {
            module->avail_parameters(param_id);
        }
        module->parameter_default_values[param_id] = param_value;

        // Log successful parameter import
        uhdm_trace("UHDM: Added parameter '%s' to module with value %s\n",
            param_name.c_str(), param_value.as_string().c_str());
    }
}

// An INTEGER-ATOM parameter (`localparam int P = A ? B : C -> D`) holds its
// value at the type's width.  A 1-bit relational / logical result left at one
// bit was SIGN-extended at every use, because the parameter is signed: P read
// as 32'hffffffff instead of 1 (MikePopoloski/slang#2116).  Convert as an
// assignment would: extend by the EXPRESSION's signedness.  Only an operation
// RHS needs it -- a constant already carries the type's width.
bool UhdmImporter::int_atom_param_resize(const UHDM::any* param, const UHDM::any* rhs,
                                         RTLIL::Const& value) {
    auto po = dynamic_cast<const UHDM::parameter*>(param);
    auto re = dynamic_cast<const UHDM::expr*>(rhs);
    if (!po || !re || re->VpiType() != vpiOperation || !po->Typespec() ||
        !po->Typespec()->Actual_typespec())
        return false;
    int aw = 0;
    switch (po->Typespec()->Actual_typespec()->UhdmType()) {
        case uhdmint_typespec: case uhdminteger_typespec: aw = 32; break;
        case uhdmshort_int_typespec: aw = 16; break;
        case uhdmlong_int_typespec: aw = 64; break;
        case uhdmbyte_typespec: aw = 8; break;
        default: return false;
    }
    if (value.size() >= aw) return false;
    RTLIL::SigSpec v(value);
    v.extend_u0(aw, is_expr_signed(re));
    value = v.as_const();
    return true;
}

// Import a module instance
// INSTANCE-ARRAY member (`mux2 #(1) LRUMuxes[N-1:0](a, b, s, y)`, cvw
// cacheLRU; `tlbcamline camlines[TLB_ENTRIES-1:0](.Match(Matches), ...)`,
// cvw tlbcam): Surelog elaborates the array into `LRUMuxes[0]`,
// `LRUMuxes[1]`, ... and hands EVERY member the full actual.  LRM 28.3.5: an
// actual as wide as (port width x member count) is partitioned, member k
// taking slice k (the lowest index at the LSBs, as for a `[N-1:0]` range);
// an actual of the port's own width goes to all members.  Connected whole,
// yosys' hierarchy pass resizes it to the LOW bits, so every member read
// `WriteEnables[0]` and drove `Matches[0]` -- the other seven camlines never
// matched (201 of 301 co-sim cycles diverged).  Returns true when `actual`
// was sliced.  Called from BOTH instance paths (module.cpp import_instance
// and uhdm2rtlil.cpp import_module_hierarchy -- the latter had no slicing).
std::vector<std::pair<int,bool>> UhdmImporter::array_object_dims(const UHDM::any* arr,
                                                                 const UHDM::any* scope) {
    std::vector<std::pair<int,bool>> dims;
    const UHDM::VectorOfrange* ranges = nullptr;
    if (auto an = dynamic_cast<const UHDM::array_net*>(arr)) ranges = an->Ranges();
    else if (auto av = dynamic_cast<const UHDM::array_var*>(arr)) ranges = av->Ranges();
    if (!ranges || ranges->empty()) return dims;
    auto saved_ci = current_instance;
    if (auto mi = dynamic_cast<const UHDM::module_inst*>(scope)) current_instance = mi;
    bool saved_fcf = force_const_fold;
    force_const_fold = true;
    for (auto r : *ranges) {
        RTLIL::SigSpec ls, rs;
        if (r->Left_expr() && r->Right_expr()) {
            ls = import_expression(r->Left_expr());
            rs = import_expression(r->Right_expr());
        }
        if (!ls.is_fully_const() || !rs.is_fully_const()) { dims.clear(); break; }
        int l = ls.as_int(), rr = rs.as_int();
        dims.push_back({std::abs(l - rr) + 1, l < rr});
    }
    force_const_fold = saved_fcf;
    current_instance = saved_ci;
    return dims;
}

// An unpacked-array port associates its actual by POSITION, left to left
// (LRM 7.6 / VHDL 6.5.7.3), but both sides are laid out natively here --
// index `lo` of each dim at the low end -- so a formal and an actual whose
// dims run in opposite directions met INDEX to index: SV `logic [7:0] d
// [3:0]` on a VHDL `(0 to 3)` port read d[0] for d(0), and a packed SV
// `[0:3][7:0]` (left row at the MSB) reached a VHDL `(0 to 3, 7 downto 0)`
// array with its rows reversed (#2053).  Reverse each dim whose direction
// differs; a packed or plain-vector actual runs left at the MSB, i.e. like a
// descending dim.  Only where one side is VHDL: the SV-to-SV case is left as
// the reader has always laid it out.
void UhdmImporter::positional_array_actual(const UHDM::module_inst* child,
                                           const std::string& port_name,
                                           const UHDM::any* high_conn,
                                           RTLIL::SigSpec& conn) {
    if (!child || conn.empty()) return;
    const UHDM::any* formal = nullptr;
    if (child->Array_nets())
        for (auto an : *child->Array_nets())
            if (an->VpiName() == port_name) { formal = an; break; }
    if (!formal && child->Variables())
        for (auto v : *child->Variables())
            if (v->VpiName() == port_name && v->UhdmType() == uhdmarray_var) { formal = v; break; }
    if (!formal) return;
    const UHDM::any* actual = nullptr;
    if (auto ro = dynamic_cast<const UHDM::ref_obj*>(high_conn)) {
        if (ro->UhdmType() != uhdmref_obj) return;  // a select: leave it
        actual = ro->Actual_group();
    } else if (high_conn && (high_conn->UhdmType() == uhdmarray_net ||
                             high_conn->UhdmType() == uhdmarray_var ||
                             high_conn->VpiType() == vpiNet ||
                             high_conn->VpiType() == vpiLogicVar)) {
        actual = high_conn;   // the elaborated view hands the object itself
    } else {
        return;   // a concatenation, a pattern, a constant: no layout to match
    }
    auto parent = dynamic_cast<const UHDM::module_inst*>(child->VpiParent());
    bool vhdl_child = !child->VpiArchitectureName().empty();
    bool vhdl_parent = parent && !parent->VpiArchitectureName().empty();
    if (!vhdl_child && !vhdl_parent) return;
    std::vector<std::pair<int,bool>> fd = array_object_dims(formal, child);
    if (fd.empty()) return;
    std::vector<std::pair<int,bool>> ad = actual ? array_object_dims(actual, parent)
                                                 : std::vector<std::pair<int,bool>>{};
    if (ad.empty()) {
        // A packed vector: its left element at the MSB, like a descending dim.
        ad = fd;
        for (auto& d : ad) d.second = false;
    }
    if (ad.size() != fd.size()) return;
    long long cnt = 1;
    bool differs = false;
    for (size_t k = 0; k < fd.size(); k++) {
        if (ad[k].first != fd[k].first) return;
        cnt *= fd[k].first;
        differs |= ad[k].second != fd[k].second;
    }
    if (!differs || cnt < 2 || conn.size() % cnt) return;
    int ew = conn.size() / (int)cnt;
    RTLIL::SigSpec out;
    for (long long s = 0; s < cnt; s++) {
        // Formal slot s -> per-dim offsets (row-major, outermost first) ->
        // the actual's offsets, reversed where the directions differ.
        long long rem = s, a = 0, stride = 1;
        std::vector<int> off(fd.size());
        for (int k = (int)fd.size() - 1; k >= 0; k--) {
            off[k] = rem % fd[k].first;
            rem /= fd[k].first;
        }
        for (int k = (int)fd.size() - 1; k >= 0; k--) {
            int o = ad[k].second == fd[k].second ? off[k] : fd[k].first - 1 - off[k];
            a += o * stride;
            stride *= fd[k].first;
        }
        out.append(conn.extract(a * ew, ew));
    }
    uhdm_trace("UHDM: port %s.%s: positional array association (%d elements of %d bits)\n",
               child->VpiName().data(), port_name.c_str(), (int)cnt, ew);
    conn = out;
}

bool UhdmImporter::slice_instance_array_actual(const UHDM::module_inst* uhdm_inst,
                                               const std::string& inst_name,
                                               const std::string& port_name,
                                               RTLIL::Cell* cell,
                                               RTLIL::SigSpec& actual) {
    if (!uhdm_inst || !cell || inst_name.empty() || inst_name.back() != ']') return false;
    RTLIL::Module* tm = design->module(cell->type);
    RTLIL::Wire* pw = tm ? tm->wire(RTLIL::escape_id(port_name)) : nullptr;
    if (!pw || pw->width <= 0 || actual.size() <= pw->width ||
        actual.size() % pw->width != 0) return false;
    auto all_digits = [](const std::string& t) {
        if (t.empty()) return false;
        for (char c : t) if (c < '0' || c > '9') return false;
        return true;
    };
    // `base[i][j][k]` -> base, {i, j, k}.  A member of a MULTI-dimensional
    // instance array (`inst [3:0][2:0][1:0]`) carries one index per
    // dimension; the actual is split over ALL members, slice 0 to the member
    // with every index at its dimension's low end.
    auto split = [&](const std::string& n, std::string& b, std::vector<int>& idx) {
        idx.clear();
        size_t e = n.size();
        while (e > 0 && n[e - 1] == ']') {
            size_t lb = n.rfind('[', e - 1);
            if (lb == std::string::npos) return false;
            std::string ks = n.substr(lb + 1, e - lb - 2);
            if (!all_digits(ks)) return false;
            idx.insert(idx.begin(), atoi(ks.c_str()));
            e = lb;
        }
        b = n.substr(0, e);
        return !idx.empty();
    };
    std::string base;
    std::vector<int> my;
    if (!split(inst_name, base, my)) return false;
    // siblings are named bare (`LRUMuxes[1]`) while inst_name may carry the
    // generate prefix
    if (size_t dot = base.rfind('.'); dot != std::string::npos) base = base.substr(dot + 1);
    // The members' parent is the enclosing module OR generate scope; both
    // list them in Modules().  The instance_array object, when Surelog links
    // it, lists exactly the members.
    const UHDM::VectorOfmodule_inst* sibs = nullptr;
    if (auto ia = uhdm_inst->Instance_array()) sibs = ia->Modules();
    if (!sibs || sibs->empty()) {
        if (auto pm = dynamic_cast<const UHDM::module_inst*>(uhdm_inst->VpiParent()))
            sibs = pm->Modules();
        else if (auto pg = dynamic_cast<const UHDM::gen_scope*>(uhdm_inst->VpiParent()))
            sibs = pg->Modules();
    }
    if (!sibs) return false;
    size_t nd = my.size();
    std::vector<int> lo(nd, 1 << 30), hi(nd, -1);
    int n = 0;
    for (auto sib : *sibs) {
        std::string sb;
        std::vector<int> si;
        if (!split(std::string(sib->VpiName()), sb, si) || sb != base || si.size() != nd)
            continue;
        n++;
        for (size_t d = 0; d < nd; d++) {
            lo[d] = std::min(lo[d], si[d]);
            hi[d] = std::max(hi[d], si[d]);
        }
    }
    if (n <= 1 || actual.size() != pw->width * n) return false;
    // Linear position, the LAST dimension fastest (LRM 23.3.3.5: the
    // rightmost index varies fastest along the actual).
    int pos = 0;
    for (size_t d = 0; d < nd; d++) {
        int ext = hi[d] - lo[d] + 1;
        int k = my[d] - lo[d];
        if (k < 0 || k >= ext) return false;
        pos = pos * ext + k;
    }
    if (pos < 0 || pos >= n) return false;
    actual = actual.extract(pos * pw->width, pw->width);
    uhdm_trace("    Instance-array member %s: port %s takes slice %d of the actual\n",
        inst_name.c_str(), port_name.c_str(), pos);
    return true;
}

void UhdmImporter::mark_port_resized(RTLIL::Cell* cell, const std::string& port, int actual_w) {
    if (!cell) return;
    RTLIL::IdString key = uid("\\uhdm_port_resized");
    std::string pn = RTLIL::unescape_id(port);
    std::string cur = cell->has_attribute(key) ? cell->get_string_attribute(key) : "";
    // One entry per port: a port marked at the widening site is not marked
    // again by the post-pass.
    std::string pfx = pn + ":";
    size_t pos = 0;
    while (pos < cur.size()) {
        size_t end = cur.find(' ', pos);
        if (end == std::string::npos) end = cur.size();
        if (cur.compare(pos, pfx.size(), pfx) == 0) return;
        pos = end + 1;
    }
    cell->set_string_attribute(key, cur.empty() ? pfx + std::to_string(actual_w)
                                                : cur + " " + pfx + std::to_string(actual_w));
}

// An assignment pattern as a port actual takes the type of the FORMAL (LRM
// 10.9 / 23.3.2.2): `.data_i('{default: '0})` on `input logic [DW-1:0]
// data_i [N]` fills all N elements.  Imported self-determined it measured ONE
// element (DW bits), `hierarchy` zero-padded the rest, and the cell was
// marked `uhdm_port_resized` -- and with a non-zero fill (`'{default: '1}`,
// `'{default: 8'hA5}`) every element but one read 0 (#1926, OpenTitan
// prim_arbiter_* data inputs tied off this way).  Only the pure `default:`
// shape is handled; an unsized fill covers every bit, a sized value is cast
// to the element width and replicated.
const UHDM::any* UhdmImporter::definition_view_port_actual(const UHDM::module_inst* inst,
                                                         const std::string& port_name) {
    if (!inst || !uhdm_design || !uhdm_design->AllModules()) return nullptr;
    std::string inst_nm = std::string(inst->VpiName());
    // The enclosing MODULE's definition: a generate-scope instance's parent
    // is the scope, so walk up past it.
    std::string par_def;
    for (const UHDM::any* p = inst->VpiParent(); p; p = p->VpiParent())
        if (p->UhdmType() == uhdmmodule_inst) { par_def = std::string(p->VpiDefName()); break; }
    if (par_def.empty()) return nullptr;
    // An instance inside a generate construct is not in Ref_modules(): the
    // definition keeps it under gen_for / gen_if / named_begin statements.
    // A name found more than once (`if (C) a u(..); else b u(..);`) is
    // ambiguous here, so give up on it.
    std::vector<const UHDM::ref_module*> hits;
    std::function<void(const UHDM::any*)> walk = [&](const UHDM::any* s) {
        if (!s) return;
        switch (s->UhdmType()) {
        case uhdmref_module:
            if (std::string(s->VpiName()) == inst_nm)
                hits.push_back(any_cast<const UHDM::ref_module*>(s));
            break;
        case uhdmgen_for: walk(any_cast<const UHDM::gen_for*>(s)->VpiStmt()); break;
        case uhdmgen_if: walk(any_cast<const UHDM::gen_if*>(s)->VpiStmt()); break;
        case uhdmgen_if_else: {
            auto g = any_cast<const UHDM::gen_if_else*>(s);
            walk(g->VpiStmt()); walk(g->VpiElseStmt());
            break;
        }
        case uhdmgen_case:
            if (auto items = any_cast<const UHDM::gen_case*>(s)->Case_items())
                for (auto ci : *items) walk(ci->Stmt());
            break;
        case uhdmnamed_begin:
            if (auto st = any_cast<const UHDM::named_begin*>(s)->Stmts())
                for (auto x : *st) walk(x);
            break;
        case uhdmbegin:
            if (auto st = any_cast<const UHDM::begin*>(s)->Stmts())
                for (auto x : *st) walk(x);
            break;
        default: break;
        }
    };
    for (auto m : *uhdm_design->AllModules()) {
        if (std::string(m->VpiDefName()) != par_def) continue;
        if (m->Ref_modules())
            for (auto rm : *m->Ref_modules())
                if (std::string(rm->VpiName()) == inst_nm) hits.push_back(rm);
        if (m->Gen_stmts())
            for (auto g : *m->Gen_stmts()) walk(g);
        break;
    }
    if (hits.size() != 1 || !hits[0]->Ports()) return nullptr;
    for (auto dp : *hits[0]->Ports())
        if (std::string(dp->VpiName()) == port_name && dp->High_conn())
            return dp->High_conn();
    return nullptr;
}

RTLIL::SigSpec UhdmImporter::port_default_pattern_actual(const UHDM::port* port, int port_w,
                                                         const UHDM::module_inst* inst) {
    if (!port || port_w <= 0) return {};
    const UHDM::any* hc = port->High_conn();
    // Surelog's elaboration folds the pattern to ONE element-sized constant
    // (`'{default: 8'hA5}` arrives as `8'd255`, value and width both wrong);
    // the definition view keeps the pattern as written.
    if (hc && hc->UhdmType() == uhdmconstant && inst)
        if (auto dv = definition_view_port_actual(inst, std::string(port->VpiName())))
            hc = dv;
    auto op = dynamic_cast<const UHDM::operation*>(hc);
    if (!op || op->VpiOpType() != vpiAssignmentPatternOp || !op->Operands() ||
        op->Operands()->size() != 1)
        return {};
    auto operand = (*op->Operands())[0];
    if (operand->UhdmType() != uhdmtagged_pattern) return {};
    auto tp = any_cast<const UHDM::tagged_pattern*>(operand);
    if (!tp->Typespec() || !tp->Pattern()) return {};
    std::string tn = std::string(tp->Typespec()->VpiName());
    if (tn.empty())
        if (auto a = tp->Typespec()->Actual_typespec()) tn = std::string(a->VpiName());
    if (tn != "default") return {};
    auto pat = dynamic_cast<const UHDM::expr*>(tp->Pattern());
    if (!pat) return {};
    // The formal must be an unpacked array: its declaration is the
    // elaborated low_conn's actual.
    const UHDM::any* decl = port->Low_conn();
    if (auto r = dynamic_cast<const UHDM::ref_obj*>(decl)) decl = r->Actual_group();
    int n = 0, ew = 0;
    bool asc = false;
    if (!decl || (decl->UhdmType() != uhdmarray_net && decl->UhdmType() != uhdmarray_var) ||
        !unpacked_decl_geometry(decl, n, ew, asc) || n * ew != port_w)
        return {};
    auto pc = dynamic_cast<const UHDM::constant*>(pat);
    bool fill = pc && pc->VpiSize() == -1;
    int saved_ctx = expression_context_width;
    expression_context_width = fill ? port_w : ew;
    RTLIL::SigSpec v = import_expression(pat);
    expression_context_width = saved_ctx;
    if (v.empty()) return {};
    if (fill && v.size() == 1)
        return RTLIL::SigSpec(v[0], port_w);
    if (v.size() != ew) {
        bool sgn = v.is_wire() && v.as_wire()->is_signed;
        if (pc && pc->Typespec() && pc->Typespec()->Actual_typespec())
            if (auto lt = dynamic_cast<const UHDM::logic_typespec*>(pc->Typespec()->Actual_typespec()))
                sgn = lt->VpiSigned();
        v.extend_u0(ew, sgn);
    }
    RTLIL::SigSpec out;
    for (int i = 0; i < n; i++) out.append(v);
    uhdm_trace("    Port %s: '{default: ...} filled %d elements of %d bits\n",
        std::string(port->VpiName()).c_str(), n, ew);
    return out;
}

void UhdmImporter::mark_implicit_port_resizes() {
    RTLIL::IdString marked = uid("\\uhdm_ports_marked");
    for (auto* mod : design->modules()) {
        if (preexisting_modules_.count(mod)) continue;
        mod->set_bool_attribute(marked);
        for (auto* cell : mod->cells()) {
            if (cell->type.str()[0] == '$' && cell->type.str().rfind("$paramod", 0) != 0)
                continue;   // an internal cell, not an instance
            RTLIL::Module* child = design->module(cell->type);
            if (!child) continue;
            for (auto& conn : cell->connections()) {
                RTLIL::Wire* pw = child->wire(conn.first);
                if (!pw || !pw->port_id) continue;
                if (conn.second.size() != 0 && conn.second.size() != pw->width)
                    mark_port_resized(cell, ustr(conn.first), conn.second.size());
            }
        }
    }
}

void UhdmImporter::import_instance(const module_inst* uhdm_inst) {
    uhdm_trace("UHDM: import_instance called for '%s' of type '%s'\n", 
        std::string(uhdm_inst->VpiName()).c_str(), 
        std::string(uhdm_inst->VpiDefName()).c_str());
    
    // Get the instance name - use full name if available for hierarchical names
    std::string inst_name;
    std::string full_name = std::string(uhdm_inst->VpiFullName());
    
    if (!full_name.empty()) {
        // Extract the hierarchical name relative to the current module
        // E.g., from "work@generate_test.gen_units[0].even_unit.adder_inst"
        // we want "gen_units[0].even_unit.adder_inst"
        
        // Find the module name in the full path
        std::string module_prefix = "work@" + module->name.substr(1); // Remove leading backslash
        size_t module_pos = full_name.find(module_prefix);
        // The match must end at a path boundary: module `csr` instantiated
        // as `dut` inside a wrapper `csr_flat` has the full name
        // `work@csr_flat.dut.g_rbr.u_register`, and a bare prefix search
        // matched the `csr` of `csr_flat`, naming the cell
        // `_flat.dut.g_rbr.u_register` -- a name nothing else (the interface
        // port expansion, the gen-scope wires) could ever match.
        while (module_pos != std::string::npos) {
            size_t e = module_pos + module_prefix.length();
            if (e == full_name.length() || full_name[e] == '.') break;
            module_pos = full_name.find(module_prefix, module_pos + 1);
        }

        if (module_pos != std::string::npos) {
            // Skip past module name and the dot
            size_t start_pos = module_pos + module_prefix.length();
            if (start_pos < full_name.length() && full_name[start_pos] == '.') {
                start_pos++;
            }
            inst_name = full_name.substr(start_pos);
        } else {
            // The RTLIL module name (possibly parameterized like $paramod\...) doesn't
            // appear verbatim in the UHDM full path.  Try stripping the current
            // elaborated-instance prefix (e.g. "work@Top.gen[0].adder") which is
            // always an ancestor of this child's full path.
            bool extracted = false;
            if (current_instance) {
                std::string ci_fullname = std::string(current_instance->VpiFullName());
                if (!ci_fullname.empty() && full_name.find(ci_fullname) == 0) {
                    size_t start_pos = ci_fullname.size();
                    if (start_pos < full_name.size() && full_name[start_pos] == '.') {
                        start_pos++;
                    }
                    inst_name = full_name.substr(start_pos);
                    extracted = true;
                }
            }
            if (!extracted) {
                // Last resort: prepend any active generate-scope path to VpiName()
                std::string gen_scope = get_current_gen_scope();
                inst_name = std::string(uhdm_inst->VpiName());
                if (!gen_scope.empty()) {
                    inst_name = gen_scope + "." + inst_name;
                }
            }
        }
    } else {
        inst_name = std::string(uhdm_inst->VpiName());
    }
    
    std::string base_module_name = std::string(uhdm_inst->VpiDefName());
    
    // Strip work@ prefix if present
    if (base_module_name.find("work@") == 0) {
        base_module_name = base_module_name.substr(5);
    }

    // Direct instantiation of a Yosys internal cell type (escaped `\$lcu`,
    // `\$add`, … module names in the source — yosys tests
    // techmap/lcu_refined.v).  read_verilog emits a cell of the PUBLIC type
    // `\$lcu` with the parameters on the cell and named connections, mapped
    // later by `techmap`; deriving a $paramod module here instead produces an
    // unknown internal-style cell type that write_rtlil's checker rejects.
    if (!base_module_name.empty() && base_module_name[0] == '$') {
        RTLIL::Cell* cell = module->addCell(new_id(inst_name),
                                            RTLIL::escape_id(base_module_name));
        add_src_attribute(cell->attributes, uhdm_inst);
        cell->set_bool_attribute(ID::module_not_derived);
        if (uhdm_inst->Param_assigns()) {
            for (auto pa : *uhdm_inst->Param_assigns()) {
                auto lhs = pa->Lhs();
                if (!lhs || !pa->Rhs()) continue;
                RTLIL::SigSpec v =
                    import_expression(dynamic_cast<const expr*>(pa->Rhs()));
                if (!v.empty() && v.is_fully_const()) {
                    RTLIL::Const pc = v.as_const();
                    pc.flags |= RTLIL::CONST_FLAG_SIGNED;
                    cell->setParam(
                        RTLIL::escape_id(std::string(lhs->VpiName())), pc);
                }
            }
        }
        if (uhdm_inst->Ports()) {
            for (auto p : *uhdm_inst->Ports()) {
                std::string pname = std::string(p->VpiName());
                if (pname.empty()) continue;
                RTLIL::SigSpec conn;
                if (auto hc = p->High_conn())
                    conn = import_expression(dynamic_cast<const expr*>(hc));
                cell->setPort(RTLIL::escape_id(pname), conn);
            }
        }
        uhdm_trace("UHDM: Created internal-cell-type instance '%s' of '%s'\n",
            inst_name.c_str(), base_module_name.c_str());
        return;
    }

    // Build parameterized module name using VpiValue format (matching import_module naming)
    std::string module_name = base_module_name;
    bool has_params = false;
    if (uhdm_inst->Param_assigns()) {
        std::string param_string;
        for (auto param : *uhdm_inst->Param_assigns()) {
            // Skip localparams - they can't be overridden
            if (auto lhs_param = dynamic_cast<const parameter*>(param->Lhs())) {
                if (lhs_param->VpiLocalParam()) continue;
            }
            std::string param_name = std::string(param->Lhs()->VpiName());

            if (auto rhs = param->Rhs()) {
                if (auto const_val = dynamic_cast<const constant*>(rhs)) {
                    std::string val_str = std::string(const_val->VpiValue());

                    // Parse value from format like "UINT:5", "INT:5"
                    size_t colon_pos = val_str.find(':');
                    std::string value_type = "";
                    if (colon_pos != std::string::npos) {
                        value_type = val_str.substr(0, colon_pos);
                        val_str = val_str.substr(colon_pos + 1);
                    }

                    if (value_type == "STRING") {
                        // Include non-empty string params (matching
                        // import_module's `\name="val"`), but SKIP empty ones
                        // (e.g. CHIP=""): the canonical module-def name omits an
                        // empty string param, so including it here made the
                        // instance cell type (e.g. r5p_hamster's `gpr`) differ
                        // from the module definition by a trailing `\CHIP=""`,
                        // turning the cell into a blackbox so synth picked the
                        // wrong top.  Keep both namings identical.
                        if (!val_str.empty()) {
                            param_string += "\\" + param_name + "=\"" + param_value_for_name(val_str) + "\"";
                            has_params = true;
                        }
                    } else if (!val_str.empty()) {
                        // Use the shared 64-bit-safe, x/z-preserving encoder so a
                        // `'1` fill default (BIN:111..1 = 2^32-1) matches the
                        // module-definition name instead of overflowing stoi and
                        // collapsing to zeros (rp32 gpio SYS_IRQ='1 -> blackbox).
                        param_string += "\\" + param_name + "=s32'"
                            + encode_param_bits32(value_type, val_str);
                        has_params = true;
                    }
                }
            }
        }
        if (has_params) {
            module_name = "$paramod\\" + base_module_name + param_string;
        }
    }

    // A `parameter type` instance is imported by import_module under a uniquified
    // name (base + any $paramod value-params + a per-type-binding signature from
    // the resolved port widths).  import_instance builds only the value-param
    // part, so WITHOUT this the cell would reference the bare `\decoder` while
    // import_module registered the module as `\decoder$typaram_...`, leaving the
    // cell an unresolved blackbox that `hierarchy -check` rejects (CVA6
    // id_stage's genblk3[0].decoder_i).  Append the same signature here so the
    // cell type matches; the authoritative name is re-read from inst_to_modname_
    // after import (the widths computed here can be approximate).
    module_name += type_param_signature(uhdm_inst);

    // Check if the module definition has interface ports
    // We need to look at the module being instantiated to see if it uses interfaces
    bool has_interface_ports = false;
    if (uhdm_design && uhdm_design->AllModules()) {
        for (const module_inst* mod_def : *uhdm_design->AllModules()) {
            std::string def_name = std::string(mod_def->VpiDefName());
            if (def_name.find("work@") == 0) {
                def_name = def_name.substr(5);
            }
            if (def_name == base_module_name) {
                has_interface_ports = module_has_interface_ports(mod_def);
                break;
            }
        }
    }
    
    // If the module has interface ports, add the interfaces_replaced_in_module attribute
    // but don't modify the module name
    if (has_interface_ports) {
        // We'll add the attribute later when creating the module
    }
    
    if (mode_debug)
        log("  Importing instance: %s of %s\n", inst_name.c_str(), module_name.c_str());
    
    // Check if the module definition exists
    RTLIL::IdString module_id = uid(RTLIL::escape_id(module_name));
    // A module under the name computed HERE can exist while this instance's
    // real module is a different one: import_instance builds the name from
    // the instance's Param_assigns only, import_module from the full
    // parameter set.  OpenTitan alert_handler's four `gen_classes[k].u_accu`
    // (no overrides) computed plain `alert_handler_accu`; the first import
    // registered `$paramod\alert_handler_accu\...` AND imported the bare
    // definition under the plain name, so classes 1..3 found that plain
    // DEFINITION module and bound to it — its prim_count cell was left
    // unspecialized and `hierarchy` rejected the Egret top.  Run import_module
    // whenever this instance has no recorded module name; for an existing
    // module it only records the name and returns.
    bool need_import = !design->module(module_id) ||
                       !inst_to_modname_.count(uhdm_inst);
    if (design->module(module_id) && need_import) {
        RTLIL::Module* saved_module = module;
        const module_inst* saved_instance = current_instance;
        auto saved_wire_map = wire_map;
        auto saved_name_map = name_map;
        auto saved_net_map = net_map;
        auto saved_gen_scope_stack = gen_scope_stack;
        auto saved_initial_signal_assignments = initial_signal_assignments;
        wire_map.clear();
        name_map.clear();
        net_map.clear();
        gen_scope_stack.clear();
        import_module(uhdm_inst);
        module = saved_module;
        current_instance = saved_instance;
        wire_map = saved_wire_map;
        name_map = saved_name_map;
        net_map = saved_net_map;
        gen_scope_stack = saved_gen_scope_stack;
        initial_signal_assignments = saved_initial_signal_assignments;
        need_import = false;
    }
    if (need_import) {
        // Module doesn't exist - import it using the elaborated UHDM instance
        // which has parameter-resolved port widths and fully elaborated generate scopes
        uhdm_trace("UHDM: Module %s doesn't exist, importing from elaborated instance\n", module_name.c_str());

        // Save current module context
        RTLIL::Module* saved_module = module;
        const module_inst* saved_instance = current_instance;
        auto saved_wire_map = wire_map;
        auto saved_name_map = name_map;
        auto saved_net_map = net_map;
        auto saved_gen_scope_stack = gen_scope_stack;
        auto saved_initial_signal_assignments = initial_signal_assignments;

        // Clear maps/state before importing child module body — the child
        // module is its own scope, so the parent's gen_scope_stack must not
        // leak in (otherwise inner wires would be named with the parent's
        // generate-scope prefix, e.g., \foo.bar[0].a instead of \bar[0].a).
        wire_map.clear();
        name_map.clear();
        net_map.clear();
        gen_scope_stack.clear();

        // Import the elaborated instance as a module
        // import_module() will build the correct parameterized name,
        // import ports with resolved widths, and import generate scopes
        import_module(uhdm_inst);

        // Restore context
        module = saved_module;
        current_instance = saved_instance;
        wire_map = saved_wire_map;
        name_map = saved_name_map;
        net_map = saved_net_map;
        gen_scope_stack = saved_gen_scope_stack;
        initial_signal_assignments = saved_initial_signal_assignments;

        // Also import the base (non-parameterized) module if it doesn't exist
        RTLIL::IdString base_module_id = uid(RTLIL::escape_id(base_module_name));
        if (!design->module(base_module_id)) {
            if (uhdm_design && uhdm_design->AllModules()) {
                for (const module_inst* mod_def : *uhdm_design->AllModules()) {
                    std::string def_name = std::string(mod_def->VpiDefName());
                    if (def_name.find("work@") == 0) {
                        def_name = def_name.substr(5);
                    }
                    if (def_name == base_module_name) {
                        // Not the definition with its `"inv"` defaults.
                        if (string_default_never_elaborated(mod_def, def_name))
                            break;
                        RTLIL::Module* saved_module2 = module;
                        const module_inst* saved_instance2 = current_instance;
                        auto saved_wire_map2 = wire_map;
                        auto saved_name_map2 = name_map;
                        auto saved_net_map2 = net_map;
                        auto saved_gen_scope_stack2 = gen_scope_stack;
                        auto saved_initial2 = initial_signal_assignments;

                        wire_map.clear();
                        name_map.clear();
                        net_map.clear();
                        gen_scope_stack.clear();

                        import_module(mod_def);

                        module = saved_module2;
                        current_instance = saved_instance2;
                        wire_map = saved_wire_map2;
                        name_map = saved_name_map2;
                        net_map = saved_net_map2;
                        gen_scope_stack = saved_gen_scope_stack2;
                        initial_signal_assignments = saved_initial2;
                        break;
                    }
                }
            }
        }
    }
    
    // import_module records the exact RTLIL name it created for THIS elaborated
    // instance (with any $paramod / $typaram specialization).  Prefer it: the
    // type_param_signature computed above can diverge from the real one because
    // a param-dependent port range only resolves to an approximate width at
    // cell-creation time (this instance's module isn't `this->module` yet).
    // Without this the cell would blackbox on the width mismatch, same failure
    // as the missing-signature case.
    {
        auto it = inst_to_modname_.find(uhdm_inst);
        if (it != inst_to_modname_.end()) {
            RTLIL::IdString real_id = uid(RTLIL::escape_id(it->second));
            if (design->module(real_id)) module_id = real_id;
        }
    }

    uhdm_trace("UHDM: Creating cell '%s' of type '%s'\n", inst_name.c_str(), ustr(module_id).c_str());
    RTLIL::Cell* cell = module->addCell(new_id(inst_name), module_id);
    retype_source_blackbox_cell(cell, uhdm_inst, base_module_name);
    
    // Add source attribute to cell
    add_src_attribute(cell->attributes, uhdm_inst);
    
    // Import user attributes
    if (uhdm_inst->Attributes()) {
        for (auto attr : *uhdm_inst->Attributes()) {
            std::string attr_name = std::string(attr->VpiName());
            if (attr_name.empty()) continue;
            cell->attributes[uid(RTLIL::escape_id(attr_name))] = import_attribute_value(attr);
            if (mode_debug)
                uhdm_trace("UHDM: Added attribute '%s' to cell '%s'\n", attr_name.c_str(), inst_name.c_str());
        }
    }
    
    // Import port connections
    if (uhdm_inst->Ports()) {
        uhdm_trace("UHDM: Processing %d ports for instance\n", (int)uhdm_inst->Ports()->size());
        int positional_port_idx = 0;
        for (auto port : *uhdm_inst->Ports()) {
            std::string port_name = std::string(port->VpiName());
            // Blackbox cells with positional args (e.g.
            // `unknown u(~i, w);` in yosys/tests/various/abc9.v
            // module abc9_test028) get ports with empty VpiName.
            // Yosys's IdString machinery asserts on empty names, so
            // fall back to `$<index>` (the Verilog frontend's own
            // positional-port convention).
            positional_port_idx++;
            if (port_name.empty()) {
                port_name = "$" + std::to_string(positional_port_idx);
            }
            
            // Get the actual connection (high_conn)
            if (port->High_conn()) {
                const any* high_conn = port->High_conn();
                uhdm_trace("    Port %s has High_conn of type %s\n", port_name.c_str(), UhdmName(high_conn->UhdmType()).c_str());

                // An explicitly EMPTY named port connection (`.tcb_xen()`) is
                // encoded by Surelog as a `vpiNullOp` operation.  It means "leave
                // this port unconnected" — there is no signal to import, so skip
                // it (passing the null op to import_expression would warn
                // "Unsupported operation type: 36").  rp32 SoC: `r5p_mouse`'s
                // unused `tcb_xen` execute-enable output is tied off this way.
                if (high_conn->UhdmType() == uhdmoperation &&
                    any_cast<const operation*>(high_conn)->VpiOpType() == vpiNullOp) {
                    uhdm_trace("    Port %s has an empty connection (.%s()); leaving unconnected\n",
                        port_name.c_str(), port_name.c_str());
                    continue;
                }

                // Check if this is an interface connection
                if (high_conn->UhdmType() == uhdmref_obj) {
                    const ref_obj* ref = any_cast<const ref_obj*>(high_conn);
                    const any* actual = ref->Actual_group();
                    
                    if (actual && actual->UhdmType() == uhdminterface_inst) {
                        const interface_inst* iface = any_cast<const interface_inst*>(actual);
                        std::string iface_name = std::string(iface->VpiName());
                        // An interface instance declared inside a GENERATE
                        // block (rggen's `rggen_bit_field_if #(32) bit_field_if();`
                        // in `g_rbr`, and `bit_field_sub_if` one block deeper)
                        // has its member wires under the scope-qualified name
                        // `g_rbr.bit_field_if.<member>`.  The bare VpiName
                        // found nothing in name_map and the port was left
                        // UNCONNECTED without a word: every rggen register's
                        // bit-field interface floated.  Qualify from the
                        // instance's elaborated full name relative to this
                        // module, and create a member wire that nothing has
                        // referenced yet instead of dropping the connection.
                        {
                            std::string ifn = std::string(iface->VpiFullName());
                            std::string ip = current_instance
                                ? std::string(current_instance->VpiFullName()) + "." : "";
                            if (!ip.empty() && ifn.compare(0, ip.size(), ip) == 0) {
                                std::string scoped = ifn.substr(ip.size());
                                if (scoped != iface_name && scoped.find('.') != std::string::npos)
                                    iface_name = scoped;
                            }
                            // An actual NAMED LIKE ONE OF THE CHILD'S OWN
                            // PORTS (tnoc_router's `tnoc_flit_if_connector
                            // u_connector (receiver_if_local, receiver_if)`,
                            // `receiver_if` being a generate-scope interface
                            // of the PARENT): Surelog can bind Actual_group()
                            // to the child's port interface instance
                            // (`...u_connector.receiver_if`).  Its members are
                            // wires nobody drives, so the connection dangled
                            // and every router input read ready = 0.  Resolve
                            // the actual by name from this generate scope out.
                            std::string cfn = std::string(uhdm_inst->VpiFullName());
                            if (!cfn.empty() && ifn.compare(0, cfn.size() + 1, cfn + ".") == 0) {
                                std::string rn0 = std::string(ref->VpiName());
                                auto has_members = [&](const std::string& cand) {
                                    auto probe = [&](const UHDM::any* v) {
                                        std::string vn = std::string(v->VpiName());
                                        return !vn.empty() && name_map.count(cand + "." + vn);
                                    };
                                    if (iface->Variables())
                                        for (auto v : *iface->Variables()) if (probe(v)) return true;
                                    if (iface->Nets())
                                        for (auto n : *iface->Nets()) if (probe(n)) return true;
                                    return false;
                                };
                                std::string scope = get_current_gen_scope();
                                std::string found;
                                // The parent's own interface instance of that
                                // name, scoped relative to this module.  Member
                                // wires of a generate-scope interface are created
                                // lazily on its first connection, so the instance
                                // is the reliable test; the name_map walk below
                                // covers a member-wire-only binding (a port).
                                // Walk the child's enclosing scopes first: the
                                // name-and-path match of
                                // find_iface_instance_by_name takes the FIRST
                                // generate iteration when the interface is
                                // declared one scope above the instance
                                // (`g_input_block[4].g_local.u_connector` was
                                // wired to `g_input_block[0].receiver_if`).
                                const UHDM::instance* pi = find_parent_iface_actual(uhdm_inst, high_conn);
                                if (!pi) pi = find_iface_instance_by_name(rn0);
                                if (pi) {
                                    std::string pfn = std::string(pi->VpiFullName());
                                    if (pfn.compare(0, cfn.size() + 1, cfn + ".") != 0 &&
                                        pfn.compare(0, ip.size(), ip) == 0)
                                        found = pfn.substr(ip.size());
                                }
                                while (found.empty() && !rn0.empty()) {
                                    std::string cand = scope.empty() ? rn0 : scope + "." + rn0;
                                    if (has_members(cand)) { found = cand; break; }
                                    if (scope.empty()) break;
                                    size_t dot = scope.rfind('.');
                                    scope = dot == std::string::npos ? "" : scope.substr(0, dot);
                                }
                                if (!found.empty()) {
                                    uhdm_trace("    Port %s: actual %s was bound to the child's own port %s; using %s\n",
                                        port_name.c_str(), rn0.c_str(), ifn.c_str(), found.c_str());
                                    iface_name = found;
                                }
                            }
                        }
                        // A WHOLE interface ARRAY handed to a child from inside a
                        // GENERATE block: `matcher u_m (.register_if(register_if))`
                        // in `g_rbr`, with `reg_if register_if[6]()` at module
                        // level.  Surelog binds that actual to the array's FIRST
                        // ELEMENT (`register_if[0]`) rather than to the array,
                        // so this branch connected one element as the unindexed
                        // `register_if.value` -- a port the child (which has
                        // register_if[0..5].value) does not declare, and
                        // `hierarchy` rejected the cell.  At module level the
                        // actual is the array itself and the array branch fans
                        // out.  Recognise the shape by the ref naming the bare
                        // array while the actual is an element, and fan out
                        // over every element the module knows.
                        {
                            std::string rn = std::string(ref->VpiName());
                            // The array may also be this module's OWN
                            // interface-array PORT passed through whole
                            // (pulpissimo fc_subsystem's `l2_hwpe_master
                            // [NB_HWPE_PORTS-1:0]` -> fc_hwpe, #1821).  Then
                            // no interface instance is recorded for it, only
                            // the per-element member wires the port import
                            // created (`l2_hwpe_master[k].req`), so take the
                            // member list from the bound element interface.
                            std::vector<std::string> port_members;
                            if (!rn.empty() && rn != std::string(iface->VpiName()) &&
                                !iface_inst_vars_.count(rn + "[0]")) {
                                auto add_m = [&](const UHDM::any* v) {
                                    std::string vn = std::string(v->VpiName());
                                    if (!vn.empty()) port_members.push_back(vn);
                                };
                                if (iface->Variables())
                                    for (auto v : *iface->Variables()) add_m(v);
                                if (iface->Nets())
                                    for (auto n : *iface->Nets()) add_m(n);
                                bool any0 = false;
                                for (auto& m : port_members)
                                    if (name_map.count(rn + "[0]." + m)) { any0 = true; break; }
                                if (!any0) port_members.clear();
                            }
                            auto elem_members = [&](const std::string& elem)
                                    -> const std::vector<std::string>* {
                                auto it = iface_inst_vars_.find(elem);
                                if (it != iface_inst_vars_.end()) return &it->second;
                                if (port_members.empty()) return nullptr;
                                for (auto& m : port_members)
                                    if (name_map.count(elem + "." + m)) return &port_members;
                                return nullptr;
                            };
                            if (!rn.empty() && rn != std::string(iface->VpiName()) &&
                                elem_members(rn + "[0]")) {
                                int bound = 0, nelem = 0;
                                while (elem_members(rn + "[" + std::to_string(nelem) + "]")) nelem++;
                                // Pair by POSITION when both declared ranges
                                // are known (see iface_array_decl_range).
                                int aL = 0, aR = nelem - 1, fL = 0, fR = nelem - 1;
                                bool by_pos = iface_array_decl_range(rn, current_instance, aL, aR) &&
                                              iface_port_decl_range(port, fL, fR) &&
                                              std::abs(aL - aR) + 1 == nelem && std::abs(fL - fR) + 1 == nelem;
                                if (!by_pos) { aL = 0; aR = nelem - 1; fL = 0; fR = nelem - 1; }
                                for (int k = 0; k < nelem; k++) {
                                    int ai = array_ordinal_index(aL, aR, k);
                                    int fi = array_ordinal_index(fL, fR, k);
                                    std::string elem = rn + "[" + std::to_string(ai) + "]";
                                    auto members = elem_members(elem);
                                    if (!members) continue;
                                    for (auto &var_name : *members) {
                                        std::string full_signal_name = elem + "." + var_name;
                                        if (!name_map.count(full_signal_name)) continue;
                                        cell->setPort(RTLIL::escape_id(port_name + "[" + std::to_string(fi) + "]." + var_name),
                                                      name_map[full_signal_name]);
                                        bound++;
                                    }
                                }
                                if (bound > 0) {
                                    uhdm_trace("    Port %s bound to interface ARRAY %s (%d elements, %d members) from a generate scope\n",
                                        port_name.c_str(), rn.c_str(), nelem, bound);
                                    continue;
                                }
                            }
                        }
                        uhdm_trace("    Port %s is connected to interface %s\n", port_name.c_str(), iface_name.c_str());

                        // For interface connections, we need to expand the interface signals
                        // and connect them individually as bus.a, bus.b, bus.c
                        auto connect_members = [&](const UHDM::any* var) {
                            std::string var_name = std::string(var->VpiName());
                            if (var_name.empty()) return;
                            std::string full_signal_name = iface_name + "." + var_name;
                            std::string port_signal_name = port_name + "." + var_name;
                            RTLIL::Wire* w = nullptr;
                            if (name_map.count(full_signal_name)) w = name_map[full_signal_name];
                            else if (iface_name.find('.') != std::string::npos) {
                                int mwid = get_width(const_cast<any*>(var), current_instance);
                                if (mwid <= 0) mwid = 1;
                                w = create_wire(full_signal_name, mwid);
                                name_map[full_signal_name] = w;
                                uhdm_trace("      Created interface member wire %s (width %d)\n",
                                    full_signal_name.c_str(), mwid);
                            }
                            if (w) {
                                cell->setPort(RTLIL::escape_id(port_signal_name), w);
                                uhdm_trace("      Connected interface signal %s to port %s\n", full_signal_name.c_str(), port_signal_name.c_str());
                            }
                        };
                        if (iface->Variables())
                            for (auto var : *iface->Variables()) connect_members(var);
                        if (iface->Nets())
                            for (auto n : *iface->Nets()) connect_members(n);
                        continue;
                    }
                }

                // The module's OWN interface PORT handed to a child inside a
                // GENERATE block: rggen block_0's
                //   generate if (1) begin : g_register_19
                //     rggen_external_register u_register (..., .bus_if(register_19_bus_if));
                // The ref_obj's actual is the MODPORT (`rggen_bus_if.master`),
                // not an interface instance -- a port is not an instance --
                // so it fell to the generic import, whose gen-scope lookup
                // wanted `g_register_19.register_19_bus_if`, found nothing,
                // and connected a fabricated 1-bit wire; the child's bus_if.*
                // then floated (the wrapper's register_19_bus_if__write_data /
                // address / strobe undriven, 301 diverging cycles).  The
                // port's member wires `register_19_bus_if.<m>` are right here
                // in this module: bind the child's `bus_if.<m>` to them, as
                // the interface-instance branch above does for an instance.
                if (high_conn->UhdmType() == uhdmref_obj) {
                    const ref_obj* pr = any_cast<const ref_obj*>(high_conn);
                    const any* pa = pr->Actual_group();
                    std::string rn = std::string(pr->VpiName());
                    if (!rn.empty() && (!pa || pa->UhdmType() == uhdmmodport)) {
                        std::string prefix = rn + ".";
                        int bound = 0;
                        for (auto w : module->wires()) {
                            std::string wn = RTLIL::unescape_id(w->name);
                            if (wn.compare(0, prefix.size(), prefix) != 0) continue;
                            std::string member = wn.substr(prefix.size());
                            if (member.empty() || member.find('.') != std::string::npos) continue;
                            cell->setPort(RTLIL::escape_id(port_name + "." + member), w);
                            bound++;
                        }
                        if (bound > 0) {
                            uhdm_trace("    Port %s bound to this module's own interface port %s (%d members)\n",
                                port_name.c_str(), rn.c_str(), bound);
                            continue;
                        }
                    }
                }

                // Interface-ARRAY element connection: `.b(arr[0])`.  Surelog
                // elaborates an interface array (`myif arr [N]`) into per-element
                // interface instances named "arr[0]","arr[1]".  The High_conn is
                // a bit_select on the array base; expand the selected element's
                // signals into individual connections (b.vld -> arr[0].vld, ...),
                // exactly like the single-interface ref_obj case above.
                if (high_conn->UhdmType() == uhdmbit_select) {
                    const bit_select* bs = any_cast<const bit_select*>(high_conn);
                    std::string base = std::string(bs->VpiName());
                    int idx = -1;
                    if (bs->VpiIndex()) {
                        RTLIL::SigSpec is = import_expression(bs->VpiIndex());
                        if (is.is_fully_const()) idx = is.as_const().as_int();
                    }
                    if (idx >= 0) {
                        std::string elem = base + "[" + std::to_string(idx) + "]";
                        auto it = iface_inst_vars_.find(elem);
                        if (it != iface_inst_vars_.end()) {
                            uhdm_trace("    Port %s connected to interface-array element %s\n",
                                port_name.c_str(), elem.c_str());
                            for (auto &var_name : it->second) {
                                std::string full_signal_name = elem + "." + var_name;
                                std::string port_signal_name = port_name + "." + var_name;
                                if (name_map.count(full_signal_name))
                                    cell->setPort(RTLIL::escape_id(port_signal_name),
                                                  name_map[full_signal_name]);
                            }
                            continue;
                        }
                        // An element of this module's own interface-PORT
                        // array: tnoc's tnoc_input_fifo
                        //   tnoc_flit_if.sender sender_if[CHANNELS]
                        //   for (genvar i ...) tnoc_flit_if_fifo u_fifo (..., .sender_if(sender_if[i]));
                        // A port is not an instance, so iface_inst_vars_ has
                        // no entry and the actual fell to the generic import
                        // -- a bit-select of the port's 1-bit placeholder
                        // wire.  The child's sender_if.* floated, and the
                        // last element connected `\sender_if 1'x`, which
                        // `hierarchy -check` rejects (no port named
                        // 'sender_if').  The element's member wires
                        // `sender_if[i].<m>` are right here: bind the child's
                        // `<port>.<m>` to them, as the own-port branch above
                        // does for a scalar interface port.
                        std::string prefix = elem + ".";
                        int bound = 0;
                        for (auto w : module->wires()) {
                            std::string wn = RTLIL::unescape_id(w->name);
                            if (wn.compare(0, prefix.size(), prefix) != 0) continue;
                            std::string member = wn.substr(prefix.size());
                            if (member.empty() || member.find('.') != std::string::npos) continue;
                            cell->setPort(RTLIL::escape_id(port_name + "." + member), w);
                            bound++;
                        }
                        if (bound > 0) {
                            uhdm_trace("    Port %s bound to interface-port array element %s (%d members)\n",
                                port_name.c_str(), elem.c_str(), bound);
                            continue;
                        }
                    }
                }

                // A SLICE of an interface array as the actual of an
                // interface-ARRAY port: tnoc's packet serializer hands two of
                // its three flit interfaces to a mux,
                //     tnoc_flit_if flit_if[3](types);
                //     tnoc_flit_if_mux u_flit_mux (.receiver_if(flit_if[0:1]), ...)
                // over `tnoc_flit_if.receiver receiver_if[ENTRIES]`.  The
                // actual is a part_select named after the array; the generic
                // expression import found no signal `flit_if`, connected an
                // EMPTY `receiver_if`, and `hierarchy` rejected the cell ("does
                // not have a port named 'receiver_if'": tnoc_error_checker,
                // tnoc_packet_serializer, tnoc_packet_deserializer).  Fan out
                // element k of the port over element lo+k of the array.
                if (high_conn->UhdmType() == uhdmpart_select) {
                    const part_select* ps = any_cast<const part_select*>(high_conn);
                    std::string base = std::string(ps->VpiName());
                    int lo = -1, hi = -1;
                    if (ps->Left_range() && ps->Right_range()) {
                        RTLIL::SigSpec l = import_expression(ps->Left_range());
                        RTLIL::SigSpec r = import_expression(ps->Right_range());
                        if (l.is_fully_const() && r.is_fully_const()) {
                            lo = std::min(l.as_const().as_int(), r.as_const().as_int());
                            hi = std::max(l.as_const().as_int(), r.as_const().as_int());
                        }
                    }
                    if (lo >= 0 && iface_inst_vars_.count(base + "[" + std::to_string(lo) + "]")) {
                        int bound = 0;
                        for (int k = 0; lo + k <= hi; k++) {
                            std::string elem = base + "[" + std::to_string(lo + k) + "]";
                            auto it = iface_inst_vars_.find(elem);
                            if (it == iface_inst_vars_.end()) break;
                            for (auto &var_name : it->second) {
                                std::string full_signal_name = elem + "." + var_name;
                                if (!name_map.count(full_signal_name)) continue;
                                cell->setPort(RTLIL::escape_id(port_name + "[" + std::to_string(k) + "]." + var_name),
                                              name_map[full_signal_name]);
                                bound++;
                            }
                        }
                        if (bound > 0) {
                            uhdm_trace("    Port %s bound to interface-array slice %s[%d:%d] (%d members)\n",
                                port_name.c_str(), base.c_str(), lo, hi, bound);
                            continue;
                        }
                    }
                }

                // Interface MODPORT connection: `.p(iface.mp)`.  Surelog
                // encodes the actual as a hier_path <iface>.<modport>, which
                // import_expression below resolves to 1'x — the child's
                // flattened `<port>.<field>` ports are then never driven and
                // `hierarchy` rejects the cell for having a port the target
                // module does not declare.  The top-level instance path
                // (uhdm2rtlil.cpp) already pairs the fields; a gen-scope
                // instance took this path instead and lost them (caliptra's
                // el2_mem `.iccm_mem_export(mem_export_local.veer_iccm)` inside
                // `if (pt.ICCM_ENABLE)`).  Gate on the port's own typespec being
                // an interface_typespec so a PLAIN port fed an interface struct
                // MEMBER (`.sys_wdt(sub.req.wdt)`) still falls through to the
                // expression import.
                if (high_conn->UhdmType() == uhdmhier_path) {
                    bool port_is_iface = false;
                    if (auto prt = port->Typespec())
                        if (auto pts = prt->Actual_typespec())
                            port_is_iface = pts->UhdmType() == uhdminterface_typespec;
                    const hier_path* hp = any_cast<const hier_path*>(high_conn);
                    std::string src_name, mp_name;
                    if (port_is_iface && hp && hp->Path_elems() && !hp->Path_elems()->empty()) {
                        src_name = std::string((*hp->Path_elems())[0]->VpiName());
                        if (hp->Path_elems()->size() > 1)
                            mp_name = std::string((*hp->Path_elems())[1]->VpiName());
                    }
                    auto it = src_name.empty() ? iface_inst_vars_.end()
                                               : iface_inst_vars_.find(src_name);
                    if (it != iface_inst_vars_.end()) {
                        // Connect only the fields the NAMED MODPORT exposes.
                        // iface_inst_vars_ lists every signal of the interface
                        // instance, but the child declares only the modport's
                        // — since import_port() stopped mirroring the whole
                        // interface onto a modport-typed port, connecting the
                        // full list makes `hierarchy` reject the cell:
                        //   ...does not have a port named
                        //   'iccm_mem_export.ic_tag_data_raw_pre'.
                        std::set<std::string> mp_fields;
                        // port-side field -> interface member it stands for,
                        // different only for a RENAMED modport port
                        // (`output .Dout(dinit)`, YosysHQ/yosys#2316).
                        std::map<std::string, std::string> mp_src;
                        if (!mp_name.empty() && uhdm_design &&
                            uhdm_design->AllInterfaces())
                            for (auto ii : *uhdm_design->AllInterfaces()) {
                                if (!ii->Modports()) continue;
                                for (auto m : *ii->Modports()) {
                                    if (std::string(m->VpiName()) != mp_name ||
                                        !m->Io_decls()) continue;
                                    for (auto io : *m->Io_decls()) {
                                        std::string fn = std::string(io->VpiName());
                                        mp_fields.insert(fn);
                                        if (auto ie = io->Expr()) {
                                            std::string en = std::string(ie->VpiName());
                                            if (!en.empty() && en != fn) mp_src[fn] = en;
                                        }
                                    }
                                }
                                if (!mp_fields.empty()) break;
                            }
                        uhdm_trace("    Port %s connected to modport %s of interface %s\n",
                            port_name.c_str(), mp_name.c_str(), src_name.c_str());
                        bool any_field = false;
                        std::set<std::string> iface_vars(it->second.begin(), it->second.end());
                        for (auto &var_name : it->second) {
                            if (!mp_fields.empty() && !mp_fields.count(var_name))
                                continue;
                            std::string full_signal_name = src_name + "." + var_name;
                            std::string port_signal_name = port_name + "." + var_name;
                            RTLIL::Wire* src_w = name_map.count(full_signal_name)
                                ? name_map[full_signal_name]
                                : module->wire(RTLIL::escape_id(full_signal_name));
                            if (!src_w) continue;
                            cell->setPort(RTLIL::escape_id(port_signal_name), src_w);
                            any_field = true;
                        }
                        for (auto &kv : mp_src) {
                            if (!iface_vars.count(kv.second)) continue;
                            std::string full_signal_name = src_name + "." + kv.second;
                            std::string port_signal_name = port_name + "." + kv.first;
                            RTLIL::Wire* src_w = name_map.count(full_signal_name)
                                ? name_map[full_signal_name]
                                : module->wire(RTLIL::escape_id(full_signal_name));
                            if (!src_w) continue;
                            cell->setPort(RTLIL::escape_id(port_signal_name), src_w);
                            any_field = true;
                        }
                        if (any_field) continue;
                    }
                }

                // Try to handle as expression directly
                RTLIL::SigSpec actual_sig;
                try {
                    // A bare interface-member VARIABLE as the actual
                    // (`.i_valid(s_axi_if.wvalid)` inside axi_sub_wr): Surelog
                    // names it `<inst path>.<this port>.<member>` — no
                    // interface port in the name — so pick the module's
                    // `<ifport>.<member>` wire when exactly one interface
                    // port carries that member.  (Ambiguous cases, e.g.
                    // `.psel(s_axi_w_if.awvalid | s_axi_r_if.arvalid)` under
                    // two AXI ports, still fall through.)
                    // ...and a bare interface-member NET the same way: inside a
                    // GENERATE scope the elaborated actual of `.clk(port.clk)`
                    // is a logic_net `clk`, in one view spelled
                    // `<inst>.<this port>.clk` (RSD DCacheArray's nested way /
                    // byte loops: every cache RAM lost its clock, "Port clk
                    // has empty connection").
                    std::string hc_full, hc_vn;
                    if (auto hv = dynamic_cast<const UHDM::variables*>(high_conn)) {
                        hc_full = std::string(hv->VpiFullName()); hc_vn = std::string(hv->VpiName());
                    } else if (auto hn = dynamic_cast<const UHDM::net*>(high_conn)) {
                        hc_full = std::string(hn->VpiFullName()); hc_vn = std::string(hn->VpiName());
                    }
                    if (!hc_vn.empty()) {
                        std::string full = hc_full;
                        std::string vn = hc_vn;
                        std::string tail = "." + port_name + "." + vn;
                        if (!vn.empty() && full.size() > tail.size() &&
                            full.compare(full.size() - tail.size(), tail.size(), tail) == 0) {
                            RTLIL::Wire* only = nullptr;
                            int nfound = 0;
                            std::string suffix = "." + vn;
                            for (auto w : module->wires()) {
                                std::string wn = w->name.str();
                                if (wn.size() > suffix.size() + 1 && wn[0] == '\\' &&
                                    wn.compare(wn.size() - suffix.size(), suffix.size(), suffix) == 0 &&
                                    wn.find('.') == wn.size() - suffix.size()) {
                                    only = w;
                                    nfound++;
                                }
                            }
                            if (nfound == 1) {
                                actual_sig = RTLIL::SigSpec(only);
                                uhdm_trace("    Port %s: interface member '%s' resolved to %s\n",
                                    port_name.c_str(), vn.c_str(), only->name.str().c_str());
                            }
                        }
                    }
                    // The other spelling of the same actual: the member
                    // resolved THROUGH the interface's own port binding, i.e.
                    // the top module's `clk` net (`work@top.clk`) -- no port
                    // in the name at all, and the definition-view lookup only
                    // covers top-level instances.  The interface definition
                    // that declares the member (by location, else by name)
                    // and the module's unique port of that type pin the wire.
                    if (actual_sig.empty() && high_conn &&
                        (high_conn->VpiType() == vpiNet || high_conn->VpiType() == vpiLogicVar)) {
                        // Inside a generate scope current_instance is the
                        // scope; the ports live on the enclosing module
                        // instance, so walk up to it.
                        const UHDM::any* cur_any = current_instance;
                        const UHDM::module_inst* src_inst = nullptr;
                        while (cur_any && !(src_inst = dynamic_cast<const UHDM::module_inst*>(cur_any)))
                            cur_any = cur_any->VpiParent();
                        actual_sig = resolve_bare_iface_member_actual(
                            high_conn, src_inst, "instance " + inst_name + " port " + port_name);
                    }
                    if (actual_sig.empty()) {
                        // An unbased-unsized fill actual (`.be_i('1)`) takes
                        // the FORMAL's width (LRM 5.7.1) -- import_constant
                        // sizes a fill by expression_context_width, which at
                        // this point is whatever the caller left (0 inside a
                        // generate scope, a stale LHS width at module scope),
                        // so CVA6 wt_dcache_mem's `gen_tag_srams[i].i_tag_sram
                        // (.be_i('1))` connected a 1-bit constant and wrote one
                        // byte lane of every tag word.  Size it by the target
                        // module's port wire; everything else is imported
                        // self-determined as before.
                        int saved_ctx_pc = expression_context_width;
                        int fill_w = 0;
                        if (auto hcc = dynamic_cast<const UHDM::constant*>(high_conn))
                            if (hcc->VpiSize() == -1)
                                if (RTLIL::Module* tm = design->module(cell->type))
                                    if (RTLIL::Wire* pw = tm->wire(RTLIL::escape_id(port_name)))
                                        fill_w = pw->width;
                        if (fill_w == 0)
                            fill_w = port_actual_context_width(high_conn, cell, port_name);
                        expression_context_width = fill_w;
                        if (RTLIL::Module* tm = design->module(cell->type))
                            if (RTLIL::Wire* pw = tm->wire(RTLIL::escape_id(port_name)))
                                actual_sig = port_default_pattern_actual(port, pw->width, uhdm_inst);
                        if (actual_sig.empty())
                            actual_sig = import_expression(any_cast<const expr*>(high_conn));
                        expression_context_width = saved_ctx_pc;
                        if (fill_w > 0)
                            uhdm_trace("    Port %s: fill literal sized to the formal (%d bits)\n",
                                port_name.c_str(), fill_w);
                    }
                } catch (...) {
                    log_warning("Failed to import port connection for %s\n", port_name.c_str());
                    actual_sig = RTLIL::SigSpec();
                }
                
                if (actual_sig.size() > 0) {
                    // Check if the target module has this port marked as an interface port
                    RTLIL::Module* target_module = design->module(cell->type);
                    if (!target_module) {
                        uhdm_trace("    Target module not found for cell type: %s\n", cell->type.str().c_str());
                    }
                    if (target_module) {
                        RTLIL::Wire* port_wire = target_module->wire(RTLIL::escape_id(port_name));
                        if (!port_wire) {
                            uhdm_trace("    Port wire not found for port: %s\n", port_name.c_str());
                        }
                        
                        // For signed constants connected to wider ports, create a signed
                        // intermediate wire so the hierarchy pass will sign-extend them.
                        // Unsigned constants are left as-is (hierarchy zero-extends).
                        if (actual_sig.is_fully_const()) {
                            const expr* high_conn_expr = any_cast<const expr*>(high_conn);
                            bool is_signed_const = false;
                            if (high_conn_expr && high_conn_expr->UhdmType() == uhdmconstant) {
                                if (auto ref_ts = high_conn_expr->Typespec()) {
                                    if (auto actual_ts = ref_ts->Actual_typespec()) {
                                        if (actual_ts->UhdmType() == uhdmint_typespec) {
                                            is_signed_const = true;
                                        }
                                    }
                                }
                            }
                            if (is_signed_const) {
                                RTLIL::Wire* signed_wire = module->addWire(NEW_ID, actual_sig.size());
                                signed_wire->is_signed = true;
                                module->connect(RTLIL::SigSpec(signed_wire), actual_sig);
                                actual_sig = RTLIL::SigSpec(signed_wire);
                                uhdm_trace("    Created signed intermediate wire for signed constant on port %s\n", port_name.c_str());
                            }
                        }
                        
                        if (port_wire && port_wire->attributes.count(uid(RTLIL::escape_id("interface_port")))) {
                            uhdm_trace("    Port %s is an interface port, creating connection wire\n", port_name.c_str());
                            
                            // For interface ports, we need to create a connection wire
                            // The wire name should follow Yosys convention: $dummywireforinterface\<interface_name>
                            std::string interface_wire_name;
                            if (actual_sig.is_wire() && actual_sig.as_wire()) {
                                std::string interface_name = actual_sig.as_wire()->name.str();
                                if (interface_name[0] == '\\') {
                                    interface_name = interface_name.substr(1);
                                }
                                interface_wire_name = "$dummywireforinterface\\" + interface_name;
                            } else {
                                // Fallback: use instance name + port name
                                interface_wire_name = "$dummywireforinterface\\" + inst_name + "_" + port_name;
                            }
                            
                            // Create or get the interface connection wire
                            RTLIL::Wire* conn_wire = module->wire(RTLIL::escape_id(interface_wire_name));
                            if (!conn_wire) {
                                conn_wire = module->addWire(RTLIL::escape_id(interface_wire_name), 1);
                                conn_wire->attributes[uid(RTLIL::escape_id("is_interface"))] = RTLIL::Const(1);
                                uhdm_trace("    Created interface connection wire: %s\n", interface_wire_name.c_str());
                            }
                            
                            // Connect the cell port to this wire
                            cell->setPort(RTLIL::escape_id(port_name), conn_wire);
                            continue;
                        }
                    }
                    // INSTANCE-ARRAY member: an actual as wide as (port width x
                    // member count) is sliced per member (LRM 28.3.5).
                    positional_array_actual(uhdm_inst, port_name, high_conn, actual_sig);
                    slice_instance_array_actual(uhdm_inst, inst_name, port_name, cell, actual_sig);
                    cell->setPort(RTLIL::escape_id(port_name), actual_sig);
                } else {
                    log_warning("Port %s has empty connection\n", port_name.c_str());
                }
                
                uhdm_trace("    Connected port %s to signal of width %d\n", port_name.c_str(), actual_sig.size());
            } else {
                uhdm_trace("    Port %s has no connection (High_conn)\n", port_name.c_str());
            }
        }
    } else {
        uhdm_trace("UHDM: No ports found for instance\n");
    }

    // Set parameters on the cell
    //for (const auto& [pname, pval] : params) {
    //    cell->setParam(RTLIL::escape_id(pname), pval);
    //}
}

// Create a wire with the given name and width
RTLIL::Wire* UhdmImporter::create_wire(const std::string& name, int width, bool upto, int start_offset) {
    uhdm_trace("UHDM: Creating wire '%s' (width=%d, upto=%d, start_offset=%d, mode_keep_names=%s)\n", 
        name.c_str(), width, upto ? 1 : 0, start_offset, mode_keep_names ? "true" : "false");
    
    // First check if we already have this wire by base name
    RTLIL::IdString base_name = uid(RTLIL::escape_id(name));
    if (module->wire(base_name)) {
        uhdm_trace("UHDM: Wire '%s' already exists, returning existing wire\n", ustr(base_name).c_str());
        return module->wire(base_name);
    }
    
    // Generate wire name (with uniquify if needed)
    RTLIL::IdString wire_name = new_id(name);
    
    // Double-check after name generation
    if (module->wire(wire_name)) {
        uhdm_trace("UHDM: Wire '%s' already exists after uniquify, returning existing wire\n", ustr(wire_name).c_str());
        return module->wire(wire_name);
    }
    
    uhdm_trace("UHDM: About to call module->addWire('%s', %d)\n", ustr(wire_name).c_str(), width);
    
    try {
        RTLIL::Wire* w = module->addWire(wire_name, width);
        w->upto = upto;
        w->start_offset = start_offset;
        uhdm_trace("UHDM: Successfully created wire '%s' (upto=%d, start_offset=%d)\n", ustr(wire_name).c_str(), w->upto ? 1 : 0, w->start_offset);
        
        // Check if this wire is being created for an interface connection
        // Interface connection wires have names like $dummywireforinterface\bus1
        std::string base_name = name;
        if (base_name.find("$dummywireforinterface\\") == 0) {
            // This is an interface connection wire
            w->attributes[uid(RTLIL::escape_id("is_interface"))] = RTLIL::Const(1);
            uhdm_trace("UHDM: Marked wire '%s' as interface connection\n", ustr(wire_name).c_str());
        }
        
        return w;
    } catch (const std::exception& e) {
        log_error("UHDM: Failed to create wire '%s': %s\n", ustr(wire_name).c_str(), e.what());
        return nullptr;
    }
}

// Generate a new unique ID
RTLIL::IdString UhdmImporter::new_id(const std::string& name) {
    std::string safe_name = name;
    
    // Handle empty names
    if (safe_name.empty()) {
        log_warning("UHDM: Creating ID for empty name, using default 'unnamed_object'\n");
        safe_name = "unnamed_object";
    }
    
    if (mode_keep_names) {
        return uid(RTLIL::escape_id(safe_name));
    } else {
        return module->uniquify(RTLIL::escape_id(safe_name));
    }
}

// Get name from UHDM object
std::string UhdmImporter::get_name(const any* uhdm_obj) {
    // Simplified implementation for getting names
    return "unnamed";
}

// Returns true if the (already-resolved) actual_typespec is a signed integral
// typespec. Covers logic/bit/int/integer/shortint/longint/byte.
bool UhdmImporter::is_typespec_signed(const UHDM::any* ts) {
    if (!ts) return false;
    switch (ts->UhdmType()) {
        case uhdmlogic_typespec:
            if (auto t = dynamic_cast<const UHDM::logic_typespec*>(ts)) return t->VpiSigned();
            break;
        case uhdmint_typespec:
            if (auto t = dynamic_cast<const UHDM::int_typespec*>(ts)) return t->VpiSigned();
            break;
        case uhdminteger_typespec:
            if (auto t = dynamic_cast<const UHDM::integer_typespec*>(ts)) return t->VpiSigned();
            break;
        case uhdmshort_int_typespec:
            if (auto t = dynamic_cast<const UHDM::short_int_typespec*>(ts)) return t->VpiSigned();
            break;
        case uhdmlong_int_typespec:
            if (auto t = dynamic_cast<const UHDM::long_int_typespec*>(ts)) return t->VpiSigned();
            break;
        case uhdmbyte_typespec:
            if (auto t = dynamic_cast<const UHDM::byte_typespec*>(ts)) return t->VpiSigned();
            break;
        case uhdmstruct_typespec:
            if (auto t = dynamic_cast<const UHDM::struct_typespec*>(ts)) return t->VpiSigned();
            break;
        case uhdmbit_typespec:
            if (auto t = dynamic_cast<const UHDM::bit_typespec*>(ts)) return t->VpiSigned();
            break;
        default:
            break;
    }
    return false;
}

// Get width from UHDM object
int UhdmImporter::get_width(const any* uhdm_obj, const UHDM::scope* inst) {
    if (!uhdm_obj) {
        uhdm_trace("UHDM: get_width called with null object\n");
        return 1;
    }
    
    try {
        uhdm_trace("UHDM: get_width analyzing object type\n");
        
        // Check if it's a hier_path (hierarchical reference like in_struct.base.data)
        if (auto hier = dynamic_cast<const UHDM::hier_path*>(uhdm_obj)) {
            uhdm_trace("UHDM: Found hier_path object\n");
            
            // Use ExprEval to get the typespec of the hier_path
            ExprEval eval;
            bool invalidValue = false;
            
            // Get the typespec using decodeHierPath
            any* typespec_obj = eval.decodeHierPath(
                const_cast<hier_path*>(hier), 
                invalidValue, 
                inst,  // Use the instance scope
                hier,  // pexpr
                ExprEval::ReturnType::TYPESPEC,  // Get the typespec
                false     // muteError
            );
            
            if (!invalidValue && typespec_obj) {
                uhdm_trace("UHDM: decodeHierPath returned typespec\n");
                
                // Get the size from the typespec
                // From Surelog: eval.size(typespec, invalidValue, context, nullptr, !sizeMode)
                uint64_t size = eval.size(typespec_obj, invalidValue, inst, typespec_obj, true, false);
                if (!invalidValue && size > 0) {
                    uhdm_trace("UHDM: ExprEval::size returned %lu\n", (unsigned long)size);
                    return size;
                } else {
                    uhdm_trace("UHDM: ExprEval::size failed or returned 0\n");
                }
            } else {
                uhdm_trace("UHDM: decodeHierPath failed to return typespec\n");
            }
        }
        
        // Check if it's a port and try to get typespec
        if (auto port = dynamic_cast<const UHDM::port*>(uhdm_obj)) {
            uhdm_trace("UHDM: Found port object\n");
            // An ARRAY of interface ports (`myif.man m [N]`): the array
            // dimension is NOT in the port typespec (which resolves to a single
            // interface_typespec) — it lives on the Low_conn's interface_array.
            // Return -N so import_port creates per-element wires m[0..N-1].<sig>
            // for EVERY modport signal (degu SoC demux's man[IFN]; else req/rsp/
            // clk/rst come out scalar \man.req and mismatch the per-element
            // connections, aborting the hierarchical netlist).
            if (auto lc = port->Low_conn()) {
                if (lc->UhdmType() == uhdmref_obj) {
                    auto a = any_cast<const UHDM::ref_obj*>(lc)->Actual_group();
                    if (a && a->UhdmType() == uhdminterface_array) {
                        auto ia = any_cast<const UHDM::interface_array*>(a);
                        int n = 0;
                        if (ia->Instances()) n = (int)ia->Instances()->size();
                        // Surelog materializes ONLY element [0] of the port's
                        // array under the child instance once the array
                        // passes through a level below the top (rggen's
                        // uart_csr -> rggen_apb_adapter -> rggen_adapter_common
                        // `register_if[REGISTERS]`): Instances() has 1 entry
                        // while the Range still says [0:REGISTERS-1].  Taking
                        // the instance count alone created ports for
                        // register_if[0] only, plus unindexed stand-ins
                        // (\register_if.active) nothing ever drove.  The
                        // declared range is the element count; the instance
                        // list is only a lower bound.
                        int n_range = 0;
                        if (ia->Ranges()) {
                            n_range = 1;
                            for (auto r : *ia->Ranges()) {
                                int l = 0, rr = 0;
                                if (r->Left_expr()) {
                                    auto s = import_expression(r->Left_expr());
                                    if (s.is_fully_const()) l = s.as_const().as_int();
                                }
                                if (r->Right_expr()) {
                                    auto s = import_expression(r->Right_expr());
                                    if (s.is_fully_const()) rr = s.as_const().as_int();
                                }
                                n_range *= std::abs(l - rr) + 1;
                            }
                        }
                        if (n_range > n) n = n_range;
                        if (n >= 1) {
                            uhdm_trace("UHDM: interface-array port '%s', %d element(s) -> width %d\n",
                                std::string(port->VpiName()).c_str(), n, -n);
                            return -n;
                        }
                    }
                }
            }
            // A `parameter type` port's OWN typespec is the generic default
            // (`logic`, 1 bit), but the elaborated instance carries the real
            // signal — a `struct_var` (or packed array) — as the port's
            // Low_conn actual.  Prefer that so a struct-typed parameter port
            // (e.g. CVA6 perf_counters `bp_resolve_t resolved_branch_i`) gets
            // its full width instead of collapsing to 1 bit.
            if (auto lc = port->Low_conn()) {
                if (lc->UhdmType() == uhdmref_obj) {
                    if (auto a = any_cast<const UHDM::ref_obj*>(lc)->Actual_group()) {
                        UHDM::UHDM_OBJECT_TYPE at = a->UhdmType();
                        // An ENUM-typed `parameter type` port too: cvw's
                        // `flopenl #(.TYPE(statetype))` has `logic [WIDTH-1:0]`
                        // (8) as the port's own typespec and the enum only on
                        // the Low_conn enum_var, so hptw's 4-bit walker state
                        // measured 8, its instance was then folded onto the
                        // paramod of ebufsmarb's 2-bit `statetype`, and the
                        // page-table walker FSM was stuck from reset
                        // (wallypipelinedcore, 298 diverging co-simulated
                        // cycles).
                        if (a != uhdm_obj &&
                            (at == uhdmstruct_var || at == uhdmpacked_array_var ||
                             at == uhdmarray_var || at == uhdmunion_var ||
                             at == uhdmenum_var)) {
                            int aw = get_width(a, inst);
                            if (aw > 1) {
                                uhdm_trace("UHDM: Port '%s' width from Low_conn %s: %d\n",
                                    std::string(port->VpiName()).c_str(),
                                    UHDM::UhdmName(at).c_str(), aw);
                                return aw;
                            }
                        }
                    }
                }
            }
            if (auto typespec = port->Typespec()) {
                uhdm_trace("UHDM: Port has typespec, calling get_width_from_typespec\n");
                int w = get_width_from_typespec(typespec, inst);
                // The elaborated port typespec range can carry an UNBOUND reference
                // that neither the frontend nor Surelog's ExprEval can resolve
                // (e.g. a stripped `[CFG.BUS.DAT-1:0]` in a specialized device
                // paramod, degu SoC tcb_dev_gpio sys_wdt/sys_rdt), silently
                // collapsing to 1.  Retry with the AllModules DEFINITION's port
                // typespec, whose range refers to the module's OWN parameter
                // (`[SYS_DAT-1:0]`).  width_from_def_port only trusts that range
                // when it is driven by a parameter present in the RTLIL module's
                // parameter_default_values (so it can only RECOVER a lost width via
                // a resolved parameter, never inflate a genuine scalar).
                // w == 0/1 only — never the interface sentinel (-1), whose port is
                // a signal bundle, not a bit-vector.
                if (w >= 0 && w <= 1 && inst) {
                    // A `parameter type` port bound to a computed-width logic
                    // vector (CVA6 load_store_unit `shift_reg
                    // #(.dtype(logic [$bits(...)-1:0]))`) leaves the PORT typespec
                    // at the generic default `logic` (1 bit), while the elaborated
                    // port VARIABLE (logic_var/enum_var/bit_var) carries the
                    // resolved range on its own typespec.  Recover from it — but
                    // only when the port typespec itself collapsed to <=1, so a
                    // genuinely wider port typespec (the packed-array `reg8_t[0:3]`
                    // case, where the NET typespec is the narrower element) is
                    // never overridden.
                    if (auto lc = port->Low_conn()) {
                        if (lc->UhdmType() == uhdmref_obj) {
                            if (auto a = any_cast<const UHDM::ref_obj*>(lc)->Actual_group()) {
                                UHDM::UHDM_OBJECT_TYPE at = a->UhdmType();
                                if (a != uhdm_obj &&
                                    (at == uhdmlogic_var || at == uhdmenum_var ||
                                     at == uhdmbit_var)) {
                                    int aw = get_width(a, inst);
                                    if (aw > 1) {
                                        uhdm_trace("UHDM: Port '%s' width from Low_conn %s var: %d\n",
                                            std::string(port->VpiName()).c_str(),
                                            UHDM::UhdmName(at).c_str(), aw);
                                        return aw;
                                    }
                                }
                            }
                        }
                    }
                    int wd = width_from_def_port(std::string(inst->VpiDefName()),
                                                 std::string(port->VpiName()), inst);
                    if (wd > w) {
                        uhdm_trace("UHDM: Port '%s' width recovered from definition typespec: %d\n",
                            std::string(port->VpiName()).c_str(), wd);
                        return wd;
                    }
                }
                return w;
            } else {
                uhdm_trace("UHDM: Port has no typespec\n");
            }
        }
        
        // A packed array of a struct/type-param net (`struct_t [N:0] sig`)
        // elaborates to a packed_array_net whose base Typespec() is null and
        // whose dims live on Ranges()/Elements() — width = element_width *
        // product(ranges), same as packed_array_var.  Without this such a net
        // collapsed to a 1-bit wire (CVA6 cva6.sv:418
        // `fetch_entry_t [NrIssuePorts-1:0] fetch_entry_if_id`, :660
        // `dcache_req_i_t [2:0] dcache_req_ports_ex_cache`), so the connected
        // submodule port (id_stage.fetch_entry_i = 366 bits) was resized from
        // 1 bit at flatten, corrupting the connection.  Checked BEFORE the
        // generic net branch (which returns 1 on the null typespec).
        if (auto pan = dynamic_cast<const UHDM::packed_array_net*>(uhdm_obj)) {
            int range_total = 1;
            if (pan->Ranges()) {
                for (auto r : *pan->Ranges()) {
                    if (r->Left_expr() && r->Right_expr()) {
                        RTLIL::SigSpec ls = import_expression(r->Left_expr());
                        RTLIL::SigSpec rs = import_expression(r->Right_expr());
                        if (ls.is_fully_const() && rs.is_fully_const())
                            range_total *= std::abs(ls.as_int() - rs.as_int()) + 1;
                    }
                }
            }
            int elem_width = 1;
            if (pan->Elements() && !pan->Elements()->empty())
                elem_width = get_width((*pan->Elements())[0], inst);
            uhdm_trace("UHDM: packed_array_net width = %d * %d = %d\n",
                elem_width, range_total, elem_width * range_total);
            return elem_width * range_total;
        }

        // Check if it's a net and try to get typespec
        if (auto net = dynamic_cast<const UHDM::net*>(uhdm_obj)) {
            uhdm_trace("UHDM: Found net object\n");
            if (auto typespec = net->Typespec()) {
                uhdm_trace("UHDM: Net has typespec, calling get_width_from_typespec\n");
                int w = get_width_from_typespec(typespec, inst);
                // Elaboration drops the anonymous outer packed dims of
                // `data_t [3:0] arr` (only `data_t` survives on the
                // elaborated net) — recover them from the def view.
                // A packed_array_net carries its outer dims ITSELF
                // (`p::fp_info_t [1:0] info_q` keeps Ranges on the net and
                // the element type as its typespec); those are applied by
                // the caller, so the def-view recovery below would count
                // them twice (info_q measured 32 for 16).  Only a plain net
                // whose dims elaboration dropped needs the def view.
                // The packed_array_net branch above measures ELEMENT 0,
                // which carries the array's name: match that the same way.
                bool own_dims = false;
                if (auto pan = dynamic_cast<const UHDM::packed_array_net*>(net))
                    own_dims = pan->Ranges() && !pan->Ranges()->empty();
                if (net->VpiParent() &&
                    net->VpiParent()->UhdmType() == uhdmpacked_array_net)
                    own_dims = true;
                if (auto mi = dynamic_cast<const UHDM::module_inst*>(inst))
                    if (auto at = typespec->Actual_typespec())
                        if (!own_dims && !std::string(at->VpiName()).empty()) {
                            int wd = widen_from_def_elem_match(
                                std::string(mi->VpiDefName()),
                                std::string(net->VpiName()), at, inst);
                            if (wd > w) return wd;
                        }
                return w;
            } else {
                uhdm_trace("UHDM: Net has no typespec\n");
            }
        }

        // packed_array_var may carry its dims either as Ranges()/Elements()
        // directly on the var (anonymous-struct form: `T [N-1:0][M-1:0] a`)
        // OR as a packed_array_typespec via Typespec() (typedef'd form:
        // `typedef u [0:1] yeah; yeah a;`).  Pick the direct-dims path
        // when present, otherwise fall through to the generic typespec
        // handler below.
        if (auto pav = dynamic_cast<const UHDM::packed_array_var*>(uhdm_obj)) {
            // Function-return case: `logic4 [1:0] f(...)` produces a
            // packed_array_var whose Typespec is a logic_typespec with
            // Elem_typespec (encoding the full type), but whose
            // Elements()[0] is a synthetic logic_var with no typespec of
            // its own.  The direct path below would then compute
            // elem_w=1 from that placeholder.  Prefer the typespec when
            // it already encodes everything (logic_typespec with
            // Elem_typespec, OR packed_array_typespec).
            if (auto ts = pav->Typespec()) {
                if (auto a = ts->Actual_typespec()) {
                    bool typespec_has_full_info = false;
                    if (a->UhdmType() == uhdmpacked_array_typespec) {
                        typespec_has_full_info = true;
                    } else if (a->UhdmType() == uhdmlogic_typespec) {
                        auto lt = dynamic_cast<const UHDM::logic_typespec*>(a);
                        if (lt && lt->Elem_typespec() != nullptr)
                            typespec_has_full_info = true;
                    }
                    if (typespec_has_full_info) {
                        int w = get_width_from_typespec(a, inst);
                        // The ts may encode only the ELEMENT type while the
                        // pav's own Ranges carry the outer dims
                        // (`hpdcache_req_data_t [ways-1:0] x` — ts is just
                        // req_data_t): multiply them in, unless the ts's
                        // outermost range DUPLICATES the pav's (the
                        // function-return form this shortcut was added for).
                        if (w > 0 && pav->Ranges() && !pav->Ranges()->empty()) {
                            const UHDM::VectorOfrange* tsrg = nullptr;
                            if (auto lt2 = dynamic_cast<const UHDM::logic_typespec*>(a))
                                tsrg = lt2->Ranges();
                            else if (auto pt2 = dynamic_cast<const UHDM::packed_array_typespec*>(a))
                                tsrg = pt2->Ranges();
                            auto eval_rng = [&](const UHDM::range* r, int& l, int& rr2) {
                                if (!r->Left_expr() || !r->Right_expr()) return false;
                                bool sf = force_const_fold;
                                force_const_fold = true;
                                RTLIL::SigSpec ls = import_expression(r->Left_expr());
                                RTLIL::SigSpec rs = import_expression(r->Right_expr());
                                force_const_fold = sf;
                                if (!ls.is_fully_const() || !rs.is_fully_const())
                                    return false;
                                l = ls.as_int();
                                rr2 = rs.as_int();
                                return true;
                            };
                            // A duplicate only when the typespec is the ANONYMOUS
                            // full type Surelog stamps on the function-return form
                            // (its ranges ARE the pav's).  A NAMED typedef's ranges
                            // are the typedef's own inner dims, never the
                            // declaration's outer ones: `hpdcache_req_data_t
                            // [RATIO-1:0][ways-1:0] data_read_words` with
                            // `typedef word_t [0:0] hpdcache_req_data_t` (a TYPE
                            // PARAMETER in hpdcache_memctrl) matched the typedef's
                            // [0:0] against the declaration's [0:0] by value,
                            // dropped both outer dims, and sized the 512-bit array
                            // to 64 -- every `data_read_words[i][j][k]` write
                            // became a 1-bit select and 56 bits of the way mux
                            // input were undriven (CVA6 hpdcache_memctrl /
                            // hpdcache_ctrl).
                            bool dup = false;
                            if (tsrg && !tsrg->empty() && a->VpiName().empty() &&
                                tsrg->size() == pav->Ranges()->size()) {
                                dup = true;
                                for (size_t ri = 0; ri < tsrg->size(); ri++) {
                                    int pl, pr, tl, tr;
                                    if (!eval_rng((*pav->Ranges())[ri], pl, pr) ||
                                        !eval_rng((*tsrg)[ri], tl, tr) ||
                                        pl != tl || pr != tr) {
                                        dup = false;
                                        break;
                                    }
                                }
                            }
                            if (!dup) {
                                bool ok = true;
                                int mult = 1;
                                for (auto r : *pav->Ranges()) {
                                    int l, rr2;
                                    if (!eval_rng(r, l, rr2)) { ok = false; break; }
                                    mult *= std::abs(l - rr2) + 1;
                                }
                                if (ok) w *= mult;
                            }
                        }
                        uhdm_trace("UHDM: packed_array_var width from typespec = %d\n", w);
                        return w;
                    }
                }
            }

            bool has_direct = (pav->Ranges() && !pav->Ranges()->empty()) &&
                              (pav->Elements() && !pav->Elements()->empty());
            if (has_direct) {
                uhdm_trace("UHDM: Found packed_array_var with direct ranges/elements\n");
                int range_total = 1;
                for (auto r : *pav->Ranges()) {
                    if (r->Left_expr() && r->Right_expr()) {
                        RTLIL::SigSpec ls = import_expression(r->Left_expr());
                        RTLIL::SigSpec rs = import_expression(r->Right_expr());
                        if (ls.is_fully_const() && rs.is_fully_const()) {
                            range_total *= std::abs(ls.as_int() - rs.as_int()) + 1;
                        }
                    }
                }
                const any* elem0 = (*pav->Elements())[0];
                // Measure the element by its OWN typespec first.  The element
                // var carries the ARRAY's name (`synced.synced` for `synced`),
                // so get_width's by-name lookups can land on the array's own
                // packed_array_typespec and count the array as one element:
                // `lc_tx_t [4:0] synced` over a typedef ALIAS of an enum
                // measured 100 bits instead of 20 (OpenTitan otp_ctrl's
                // lc_escalate_en, 576 for 48; issue #1745).
                int elem_width = 0;
                if (auto ev = dynamic_cast<const UHDM::expr*>(elem0))
                    if (ev->Typespec())
                        if (auto ets = ev->Typespec()->Actual_typespec())
                            elem_width = get_width_from_typespec(ets, inst);
                if (elem_width <= 0)
                    elem_width = get_width(elem0, inst);
                // Local-var case: `logic4 [1:0] x` keeps the outer
                // range on pav->Ranges() and stores just the ELEMENT
                // typespec (logic4) on pav->Typespec().  Elements()[0]
                // is a synthetic logic_var with no typespec, so the
                // recursive get_width returns 1.  Recover the real
                // element width from pav->Typespec().
                if (elem_width <= 1) {
                    if (auto ts = pav->Typespec()) {
                        if (auto a = ts->Actual_typespec()) {
                            int w = get_width_from_typespec(a, inst);
                            if (w > elem_width) elem_width = w;
                        }
                    }
                }
                int total = range_total * elem_width;
                uhdm_trace("UHDM: packed_array_var width = %d (ranges=%d, elem_w=%d)\n",
                    total, range_total, elem_width);
                return total;
            }
            // else: fall through to the generic `variables` Typespec path below.
        }

        // Check if it's a net and try to get typespec
        if (auto variable = dynamic_cast<const UHDM::variables*>(uhdm_obj)) {
            uhdm_trace("UHDM: Found net object\n");
            if (auto typespec = variable->Typespec()) {
                uhdm_trace("UHDM: Net has typespec, calling get_width_from_typespec\n");
                int w = get_width_from_typespec(typespec, inst);
                // Elaboration drops the anonymous outer packed dims of
                // `data_t [3:0] arr` (only `data_t` survives on the
                // elaborated var) — recover them from the def view.
                if (auto mi = dynamic_cast<const UHDM::module_inst*>(inst))
                    if (auto at = typespec->Actual_typespec())
                        if (!std::string(at->VpiName()).empty()) {
                            int wd = widen_from_def_elem_match(
                                std::string(mi->VpiDefName()),
                                std::string(variable->VpiName()), at, inst);
                            if (wd > w) return wd;
                        }
                // The elaborated var range may carry a substituted override
                // hier_path (`[CFG_LSU.BUS.ADR-1:0]`, degu SoC tcb_lite_lib_decoder
                // `adr`) that references a parent-scope param unresolvable here and
                // collapses to 1.  Recover from the AllModules DEFINITION var
                // typespec, whose range refers to the module's own parameter.
                if (w >= 0 && w <= 1) {
                    if (auto mi = dynamic_cast<const UHDM::module_inst*>(inst)) {
                        int wd = width_from_def_var(std::string(mi->VpiDefName()),
                                                    std::string(variable->VpiName()),
                                                    inst);
                        if (wd > w) return wd;
                    }
                }
                return w;
            } else {
                uhdm_trace("UHDM: Net has no typespec\n");
            }
        }

        if (auto variable = dynamic_cast<const UHDM::io_decl*>(uhdm_obj)) {
            uhdm_trace("UHDM: Found net object\n");
            if (auto typespec = variable->Typespec()) {
                uhdm_trace("UHDM: Net has typespec, calling get_width_from_typespec\n");
                int w = get_width_from_typespec(typespec, inst);
                // Multiply by any UNPACKED array dimensions carried on the
                // io_decl itself (`logic [2:0] mat [3:0]` -> packed 3 * unpacked
                // 4 = 12) so a whole-array argument flattens to the right width
                // (SelectFromUnpackedInFunction / 2DUnpackedFunctionArgument).
                if (variable->Ranges())
                    for (auto r : *variable->Ranges()) {
                        if (!r->Left_expr() || !r->Right_expr()) continue;
                        RTLIL::SigSpec l = import_expression(r->Left_expr());
                        RTLIL::SigSpec rr = import_expression(r->Right_expr());
                        if (l.is_fully_const() && rr.is_fully_const())
                            w *= std::abs(l.as_const().as_int() - rr.as_const().as_int()) + 1;
                    }
                return w;
            } else {
                uhdm_trace("UHDM: Net has no typespec\n");
            }
        }
        
        uhdm_trace("UHDM: Object is neither port nor net, or no typespec found\n");
        
    } catch (...) {
        uhdm_trace("UHDM: Exception in get_width\n");
    }
    
    uhdm_trace("UHDM: Defaulting to width=1\n");
    return 1;
}

// A struct member (or net) typed by a `parameter type` keeps the
// DECLARATION DEFAULT typespec (`parameter type cbo_t = logic` → 1 bit)
// in the elaborated model — Surelog doesn't propagate the binding into
// shared typespec_members.  Detect it by matching against the DEF
// module's type-parameter defaults (same object or same source location)
// and substitute the INSTANCE's bound type (CVA6 store_buffer's queue
// struct sized cbo_op at 1 bit instead of 8 — 532 vs 560-bit queues).
// Returns the input unchanged when no binding applies, so callers can
// use it unconditionally (also needed by calculate_struct_member_offset:
// cva6_tlb's anonymous struct member `pte_cva6_t pte` must descend into
// the BOUND struct's members, not the 1-bit default).
const UHDM::typespec* UhdmImporter::resolve_type_param_typespec(
        const UHDM::typespec* ts_c, const UHDM::scope* inst) {
    if (!ts_c) return ts_c;
    if (!uhdm_design || !uhdm_design->AllModules()) return ts_c;
    // CHAINED type parameters (`parameter type resp_t = base_resp_t`,
    // type_param_unpacked_port / CVA6 hpdcache) can make one parameter's
    // binding point at ANOTHER parameter's default, whose resolution points
    // back — the caller's resolve/recurse pattern then ping-pongs forever.
    // Iterate to a fixed point here with a seen-set so the result is stable:
    // resolving the returned typespec again returns it unchanged.
    std::set<const UHDM::typespec*> tp_seen;
    const UHDM::typespec* tp_cur = ts_c;
    for (int tp_it = 0; tp_it < 8; tp_it++) {
        if (!tp_seen.insert(tp_cur).second) return ts_c;   // cycle: keep original
        const UHDM::typespec* tp_next =
            resolve_type_param_typespec_step(tp_cur, inst);
        if (tp_next == tp_cur) break;
        tp_cur = tp_next;
    }
    return tp_cur;
}

// The enclosing module instance of a node, skipping GENERATE SCOPES.  A
// generate block is a `scope` but not a `module_inst`, so stepping straight to
// `VpiParent()` as a module_inst stops an ancestor walk dead at the first
// generate block -- and that is where the type-parameter bindings above it
// live.  PULP's cc_stream_xbar declares `spill_data_t = struct packed {
// payload_t data; idx_inp_t idx; }` inside `for (genvar j ...) begin : gen_outs`
// and relays it to cc_spill_register: measured from the child instance the walk
// never reached the xbar, `payload_t` fell back to its default
// `logic [DataWidth-1:0]` (DataWidth = 1), and the spill register's data port
// came out 3 bits instead of 56.  The identical code OUTSIDE a generate block
// resolved correctly, which is why this survived so long.
static const UHDM::module_inst* enclosing_module_inst(const UHDM::any* n) {
    for (const UHDM::any* p = n ? n->VpiParent() : nullptr; p; p = p->VpiParent())
        if (auto mi = dynamic_cast<const UHDM::module_inst*>(p))
            return mi;
    return nullptr;
}

const UHDM::typespec* UhdmImporter::resolve_type_param_typespec_step(
        const UHDM::typespec* ts_c, const UHDM::scope* inst) {
    auto mi = dynamic_cast<const UHDM::module_inst*>(
        current_instance ? (const UHDM::scope*)current_instance : inst);
    // A port actual of a child cell (`.data_i(r_req.r_dp_req)`) is imported
    // by import_module_hierarchy after the parent's body import has
    // returned: both `current_instance` and `inst` are null there, and a
    // struct member declared over a `parameter type` then measured as its
    // declaration default.  idma_backend_rw_axi's `read_meta_channel_t
    // ar_req` (bound to the 63-bit AXI AR channel by the synth wrapper)
    // measured 1 bit, so `r_req.r_dp_req` was sliced at [11:1] of the
    // 74-bit request instead of [73:63] -- cheshire's six idma_backend_synth
    // rows, `differs`.  The parent instance is what the hierarchy walk is
    // creating cells for; resolve against it.
    if (!mi) mi = hier_instance_;

    // A TYPE PARAMETER named inside a GENERATE BLOCK arrives as an
    // `unsupported_typespec` carrying only the name.  A generate block is its
    // own scope in Surelog and does not carry the enclosing module's
    // parameters, so the type lookup there found nothing -- while the same
    // name one line OUTSIDE the generate block resolves normally.  Every
    // consumer measures an unsupported typespec as ONE BIT, so PULP
    // axi_id_prepend's `slv_b_chan_t'(mst_b_chans_i[i])` (written inside
    // `for (genvar i..)`) kept bit 0 of the B channel and zero-filled the
    // other four.  The binding is right here on the elaborated instance:
    // resolve by name, walking out for a relayed parameter.
    if (ts_c->UhdmType() == uhdmunsupported_typespec &&
        !ts_c->VpiName().empty()) {
        std::string want(ts_c->VpiName());
        for (int depth = 0; mi && depth < 8; depth++,
             mi = enclosing_module_inst(mi)) {
            if (!mi->Parameters()) continue;
            for (auto p : *mi->Parameters()) {
                if (p->UhdmType() != uhdmtype_parameter) continue;
                if (std::string(p->VpiName()) != want) continue;
                auto tp = any_cast<const UHDM::type_parameter*>(p);
                if (tp->Typespec() && tp->Typespec()->Actual_typespec() &&
                    tp->Typespec()->Actual_typespec() != ts_c) {
                    uhdm_trace("UHDM: gen-scope type parameter '%s' -> instance-bound type\n",
                        want.c_str());
                    return tp->Typespec()->Actual_typespec();
                }
            }
        }
        // Not a type parameter: a $unit-scope typedef whose MEMBER TYPE names a
        // package type imported into $unit.  RSD's IntALU.sv is
        //
        //     import BasicTypes::*;                    // DataPath = logic[31:0]
        //     typedef struct packed { logic carry; DataPath data; } IntAdderResult;
        //
        // at FILE scope, and Surelog leaves the `data` member's
        // Actual_typespec an `unsupported_typespec` named `DataPath` -- the
        // design-level typedef it DID resolve is registered under the
        // qualified name `BasicTypes::DataPath`, which the unqualified
        // reference never matched.  Measured as one bit, IntAdderResult came
        // out 2 bits instead of 33 and IntALU's `aluDataOut` kept bit 0 and
        // zero-filled the other 31 (rtl=00006036 uhdm=00000000).
        // package_typespec_map already carries both spellings, so look the
        // name up there -- bare, and tail-of-qualified for a `pkg::type`
        // reference Surelog also failed to bind.
        {
            auto pit = package_typespec_map.find(want);
            if (pit == package_typespec_map.end()) {
                auto cpos = want.rfind("::");
                if (cpos != std::string::npos)
                    pit = package_typespec_map.find(want.substr(cpos + 2));
            }
            if (pit != package_typespec_map.end() && pit->second &&
                pit->second != ts_c) {
                uhdm_trace("UHDM: unsupported typespec '%s' resolved to package type %s\n",
                    want.c_str(), UhdmName(pit->second->UhdmType()).c_str());
                return pit->second;
            }
        }
        return ts_c;
    }
    // A function inlined for `u_selector.mux(...)`: the INTERFACE INSTANCE
    // named by method_call_inst_ binds the type parameter (DATA_TYPE =
    // tnoc_flit), not the calling module.  Match the definition's default
    // typespec against the instance's type parameters the same way.
    if (method_call_inst_) {
        const UHDM::instance* ii = method_call_inst_;
        std::string dn = std::string(ii->VpiDefName());
        const UHDM::instance* def = nullptr;
        if (uhdm_design->AllInterfaces())
            for (auto m : *uhdm_design->AllInterfaces())
                if (std::string(m->VpiDefName()) == dn) { def = m; break; }
        if (!def)
            for (auto m : *uhdm_design->AllModules())
                if (std::string(m->VpiDefName()) == dn) { def = m; break; }
        if (def && def != ii && def->Parameters() && ii->Parameters()) {
            for (auto dp : *def->Parameters()) {
                if (dp->UhdmType() != uhdmtype_parameter) continue;
                auto dtp = any_cast<const UHDM::type_parameter*>(dp);
                const UHDM::typespec* d_at =
                    (dtp->Typespec() ? dtp->Typespec()->Actual_typespec() : nullptr);
                if (!d_at) continue;
                bool match = (d_at == ts_c) ||
                             (d_at->UhdmType() == ts_c->UhdmType() &&
                              d_at->VpiLineNo() == ts_c->VpiLineNo() &&
                              d_at->VpiColumnNo() == ts_c->VpiColumnNo() &&
                              d_at->VpiFile() == ts_c->VpiFile());
                if (!match) continue;
                for (auto ip : *ii->Parameters()) {
                    if (ip->UhdmType() != uhdmtype_parameter) continue;
                    if (ip->VpiName() != dp->VpiName()) continue;
                    auto itp = any_cast<const UHDM::type_parameter*>(ip);
                    if (itp->Typespec() && itp->Typespec()->Actual_typespec() &&
                        itp->Typespec()->Actual_typespec() != ts_c) {
                        uhdm_trace("UHDM: type parameter '%s' -> the method-call instance's type\\n",
                            std::string(dp->VpiName()).c_str());
                        return itp->Typespec()->Actual_typespec();
                    }
                }
            }
        }
    }
    mi = dynamic_cast<const UHDM::module_inst*>(
        current_instance ? (const UHDM::scope*)current_instance : inst);
    if (!mi) mi = hier_instance_;   // the port-actual context, see above
    // The default typespec may have been declared by an ANCESTOR that RELAYS
    // its own type parameter down (CVA6 issue_stage passes scoreboard_entry_t
    // to the scoreboard: the elem default inside the scoreboard's clone of
    // forwarding_t is issue_stage's `= logic` at issue_stage.sv:25:41).
    // Matching only against the CURRENT instance's definition then fails and
    // the member collapsed to 1 bit (fwd_o 24 vs 3860, sbe 8 vs 3504 — the
    // RAW-hazard check read all-zero rd values).  Walk UP the elaborated
    // instance chain and try each level: the declaring ancestor's instance
    // carries the binding.
    for (int depth = 0; mi && depth < 8; depth++,
         mi = enclosing_module_inst(mi)) {
        bool has_tp = false;
        if (mi->Parameters())
            for (auto p : *mi->Parameters())
                if (p->UhdmType() == uhdmtype_parameter) { has_tp = true; break; }
        if (!has_tp) continue;
        std::string dn = std::string(mi->VpiDefName());
        const UHDM::module_inst* def = nullptr;
        for (auto m : *uhdm_design->AllModules())
            if (std::string(m->VpiDefName()) == dn) { def = m; break; }
        if (!def || def == mi || !def->Parameters()) continue;
        for (auto dp : *def->Parameters()) {
            if (dp->UhdmType() != uhdmtype_parameter) continue;
            auto dtp = any_cast<const UHDM::type_parameter*>(dp);
            const UHDM::typespec* d_at =
                (dtp->Typespec() ? dtp->Typespec()->Actual_typespec() : nullptr);
            if (!d_at) continue;
            bool match = (d_at == ts_c) ||
                         (d_at->UhdmType() == ts_c->UhdmType() &&
                          d_at->VpiLineNo() == ts_c->VpiLineNo() &&
                          d_at->VpiColumnNo() == ts_c->VpiColumnNo() &&
                          d_at->VpiFile() == ts_c->VpiFile());
            if (!match) continue;
            for (auto ip : *mi->Parameters()) {
                if (ip->UhdmType() != uhdmtype_parameter) continue;
                if (ip->VpiName() != dp->VpiName()) continue;
                auto itp = any_cast<const UHDM::type_parameter*>(ip);
                if (itp->Typespec() && itp->Typespec()->Actual_typespec() &&
                    itp->Typespec()->Actual_typespec() != ts_c) {
                    uhdm_trace("UHDM: type-param member default '%s' -> instance-bound type\n",
                        std::string(dp->VpiName()).c_str());
                    return itp->Typespec()->Actual_typespec();
                }
            }
        }
    }
    return ts_c;
}

// A typespec whose parent chain reaches a `type_parameter` before it reaches
// its own module is a CLONE that Surelog copied into the RECEIVING instance.
// Its parameter references are unbound there.  Return the ancestor instance
// that DECLARED the type -- the one whose typedef list holds a typespec with
// the same name and source location -- or nullptr when this is not a clone.
const UHDM::module_inst*
UhdmImporter::declaring_instance_of_cloned_typespec(const UHDM::any* typespec) {
    const UHDM::any* p = typespec->VpiParent();
    const UHDM::type_parameter* tp = nullptr;
    for (int hops = 0; p && hops < 16; p = p->VpiParent(), hops++) {
        if (p->UhdmType() == uhdmmodule_inst)
            return nullptr;                 // declared right here, not a clone
        if (p->UhdmType() == uhdmtype_parameter) {
            tp = any_cast<const UHDM::type_parameter*>(p);
            break;
        }
    }
    std::string name(typespec->VpiName());
    std::string file(typespec->VpiFile());
    int line = typespec->VpiLineNo();

    if (!tp) {
        // A relayed type parameter (mid -> inner -> leaf) arrives with NO
        // parent at all and with its member names stripped of any instance
        // prefix (`aw_t.addr.ADDR_WIDTH`).  Its source location is then the
        // only link back to the declaring scope: take the elaborated instance
        // that declares a typedef at that exact location, preferring one on
        // the path above the instance being imported.
        if (typespec->VpiParent() != nullptr || file.empty())
            return nullptr;
        build_elab_index();
        auto it = elab_typedef_owners_.find(file + ":" + std::to_string(line) +
                                            ":" + name);
        if (it == elab_typedef_owners_.end() || it->second.empty())
            return nullptr;
        // A module's OWN typedef is not a relayed clone.  The AllModules
        // definition pass imports `dmi_jtag` with its parameter DEFAULTS and
        // shares the `dmi_t` typespec node with the elaborated instance
        // `rv_dm.dap` (NumDmiWordAbits = 7); the node has no parent, so it
        // looked like a detached clone and was measured in that instance:
        // the `dmi` net came out 41 bits while the member offsets, folded in
        // the definition's own scope, said address = [49:34].  `dmi.address`
        // then built a chunk past the wire and the whole egret chip read
        // aborted on an RTLIL assertion.  When the owning instance is an
        // instance of the very module being imported, measure locally.
        if (auto cmi = dynamic_cast<const UHDM::module_inst*>(current_instance)) {
            std::string cdef(cmi->VpiDefName());
            for (auto cand : it->second)
                if (cand != cmi && std::string(cand->VpiDefName()) == cdef)
                    return nullptr;
        }
        for (const UHDM::any* a = current_instance; a; a = a->VpiParent())
            for (auto cand : it->second)
                if (cand == a)
                    return cand;
        return it->second.front();
    }

    // Start above the instance the type parameter belongs to: the binding was
    // written by its parent, and for a relayed parameter (mid -> inner -> leaf)
    // the declaration may be several levels up.
    for (const UHDM::any* a = tp->VpiParent(); a; a = a->VpiParent()) {
        if (a->UhdmType() != uhdmmodule_inst)
            continue;
        auto mi = any_cast<const UHDM::module_inst*>(a);
        if (!mi->Typespecs())
            continue;
        for (auto ts : *mi->Typespecs()) {
            if (!ts || ts == typespec)
                continue;
            if (std::string(ts->VpiName()) == name &&
                ts->VpiLineNo() == line &&
                std::string(ts->VpiFile()) == file)
                return mi;
        }
    }
    return nullptr;
}

// A type parameter's own DEFAULT is not a typedef, so the typedef scan in
// declaring_instance_of_cloned_typespec never finds it.  Relay one level down
// WITHOUT the parameter the default depends on --
//
//   module child #(parameter IdxWidth = pk::idx_width(NoIndices),   // 4 here
//                  parameter type idx_t = logic [IdxWidth-1:0]);
//     grandchild #(.idx_t(idx_t)) u (...);     // relays the TYPE, not NoIndices
//
// -- and the grandchild's `idx_t` is bound to CHILD's typespec but measured in
// the GRANDCHILD's scope, where IdxWidth sits at its own default 1.  Every
// idx_t port then came out ONE BIT: PULP axi_lite_mailbox_slave reaches
// common_cells' cc_addr_decode_dync this way and its `idx_o` was 1 bit against
// read_slang's 4, so the parent tied `idx_o[3:1]` to zero.
//
// Match the declaring parameter by POINTER IDENTITY, never by source location:
// an earlier attempt matched file/line/column, several type parameters share a
// line, and it picked the wrong one (map_i became 4 bits instead of 66).
const UHDM::module_inst*
UhdmImporter::declaring_instance_of_typeparam_default(const UHDM::any* typespec) {
    if (!typespec || !uhdm_design || !uhdm_design->AllModules()) return nullptr;
    if (!typeparam_default_def_built_) {
        typeparam_default_def_built_ = true;
        for (auto m : *uhdm_design->AllModules()) {
            if (!m->Parameters()) continue;
            for (auto p : *m->Parameters()) {
                if (p->UhdmType() != uhdmtype_parameter) continue;
                auto tp = any_cast<const UHDM::type_parameter*>(p);
                if (!tp->Typespec() || !tp->Typespec()->Actual_typespec()) continue;
                // emplace keeps the FIRST declaring module, as the scan did.
                typeparam_default_def_.emplace(tp->Typespec()->Actual_typespec(),
                                               std::string(m->VpiDefName()));
            }
        }
    }
    std::string decl_def;
    if (auto it = typeparam_default_def_.find(typespec); it != typeparam_default_def_.end())
        decl_def = it->second;
    if (decl_def.empty()) {
        // An ELABORATED instance carries its own copy of an un-overridden
        // type parameter's default -- resolve_type_param_typespec hands that
        // copy back, not the definition's node -- so the pointer scan above
        // never matches it and the typespec was measured in the RECEIVING
        // scope, where the parameter its range is written over sits at its
        // own default.  PULP axi_lite_mailbox_intf declares
        // `parameter int unsigned AXI_ADDR_WIDTH = 32'd0` and
        // `parameter type addr_t = logic [AXI_ADDR_WIDTH-1:0]`, builds its
        // channel structs over `addr_t`, and relays the request struct two
        // modules down: every `ar.addr` / `aw.addr` member measured [-1:0],
        // two bits, and the slave's address decoder saw two bits of the
        // address -- 280 of 301 co-simulated cycles diverged while the plain
        // axi_lite_mailbox (no type-parameter hop) was clean.  Match the
        // ancestors' INSTANCE type-parameter actuals by pointer, and when
        // current_instance is not set (a port actual being imported), find
        // the owning instance through the copy's own parent chain.
        for (const UHDM::any* a = current_instance; a; a = a->VpiParent()) {
            auto mi = dynamic_cast<const UHDM::module_inst*>(a);
            if (!mi || !mi->Parameters()) continue;
            for (auto p : *mi->Parameters()) {
                if (p->UhdmType() != uhdmtype_parameter) continue;
                auto tp = any_cast<const UHDM::type_parameter*>(p);
                if (tp->Typespec() && tp->Typespec()->Actual_typespec() == typespec)
                    return mi;
            }
        }
        bool via_tp = false;
        for (const UHDM::any* q = typespec->VpiParent(); q; q = q->VpiParent()) {
            if (q->UhdmType() == uhdmtype_parameter) { via_tp = true; continue; }
            if (q->UhdmType() == uhdmmodule_inst)
                return via_tp ? any_cast<const UHDM::module_inst*>(q) : nullptr;
        }
        return nullptr;
    }
    // The relay runs downward, so the declaring module's elaborated instance
    // is an ANCESTOR of the one being imported.
    for (const UHDM::any* a = current_instance; a; a = a->VpiParent()) {
        if (a->UhdmType() != uhdmmodule_inst) continue;
        auto mi = any_cast<const UHDM::module_inst*>(a);
        if (std::string(mi->VpiDefName()) == decl_def) return mi;
    }
    return nullptr;
}

// Helper function to get width from typespec
int UhdmImporter::get_width_from_typespec(const UHDM::any* typespec, const UHDM::scope* inst) {
    if (typespec && typespec->UhdmType() == uhdmlogic_typespec)
        typespec = resolve_iface_port_typedef(any_cast<const UHDM::typespec*>(typespec));
    if (!typespec) return 1;

    if (auto ts_c = dynamic_cast<const UHDM::typespec*>(typespec)) {
        const UHDM::typespec* bound = resolve_type_param_typespec(ts_c, inst);
        if (bound != ts_c)
            return get_width_from_typespec(bound, inst);
    }

    // A typespec reached through a TYPE PARAMETER is a CLONE.  Surelog copies
    // the typedef into the RECEIVING instance, and the copy's parameter
    // references lose their binding: under `inner #(.aw_t(aw_t))` the cloned
    // `aw_t` carries
    //
    //     ref_obj (work@dut.u_m.u_i.aw_t.aw_t.addr.ADDR_WIDTH)   <- no vpiActual
    //
    // for `logic [ADDR_WIDTH-1:0] addr`.  The receiving module has no
    // ADDR_WIDTH of its own, so the reference resolves to nothing, the range
    // collapses to the degenerate `[-1:0]` and the member measures 2 bits
    // instead of 32.  PULP's axi_cut is the same shape (`output axi_req_t
    // mst_req_o` with `.data_o(mst_req_o.aw)`): `mst_req_o.aw` came out 41
    // bits instead of 72 and axi_cut_intf reported 125 undriven nets against
    // read_slang's 2.
    //
    // The values live in the instance that DECLARED the type.  Find it by
    // walking the instance ancestors of the type parameter until one lists a
    // typedef with this typespec's name and source location, then measure
    // there -- with `current_instance` moved along, because that (not the
    // `inst` argument) is what import_ref_obj resolves names against.
    if (!in_typespec_width_retry_) {
        const UHDM::module_inst* decl = declaring_instance_of_cloned_typespec(typespec);
        if (!decl) decl = declaring_instance_of_typeparam_default(typespec);
        if (decl) {
            if (decl != current_instance) {
                struct DeclScope {
                    UhdmImporter& i_;
                    const UHDM::module_inst* saved_inst_;
                    const UHDM::scope* saved_scope_;
                    DeclScope(UhdmImporter& i, const UHDM::module_inst* decl)
                        : i_(i), saved_inst_(i.current_instance),
                          saved_scope_(i.current_scope) {
                        i_.in_typespec_width_retry_ = true;
                        i_.current_instance = decl;
                        i_.current_scope = nullptr;
                    }
                    ~DeclScope() {
                        i_.current_scope = saved_scope_;
                        i_.current_instance = saved_inst_;
                        i_.in_typespec_width_retry_ = false;
                    }
                } _decl_scope(*this, decl);
                int w = get_width_from_typespec(typespec, decl);
                if (mode_debug)
                    uhdm_trace("    type-parameter typespec measured %d in its declaring "
                        "instance %s\n", w, std::string(decl->VpiFullName()).c_str());
                return w;
            }
        }
    }

    try {
        uhdm_trace("UHDM: Analyzing typespec for width determination\n");
        uhdm_trace("UHDM: Typespec UhdmType = %d\n", typespec->UhdmType());
        
        // Check if this is a ref_typespec and follow the reference
        if (typespec->UhdmType() == uhdmref_typespec) {
            uhdm_trace("UHDM: Found ref_typespec, following reference\n");
            if (auto ref_typespec = dynamic_cast<const UHDM::ref_typespec*>(typespec)) {
                if (auto actual = ref_typespec->Actual_typespec()) {
                    uhdm_trace("UHDM: Following to actual typespec (UhdmType = %s)\n", UhdmName(actual->UhdmType()).c_str());
                    // Check if the actual type is an interface
                    if (actual->UhdmType() == uhdminterface_typespec) {
                        uhdm_trace("UHDM: Found interface_typespec through reference\n");
                        return -1;  // Special value to indicate interface type
                    }
                    // Otherwise recurse to get the actual width
                    return get_width_from_typespec(actual, inst);
                } else {
                    // Try to resolve package type reference
                    std::string type_name = std::string(ref_typespec->VpiName());
                    uhdm_trace("UHDM: ref_typespec has no actual_typespec, checking package types for: %s\n", type_name.c_str());
                    
                    // Check if this is a package type reference
                    if (package_typespec_map.count(type_name)) {
                        const UHDM::typespec* pkg_typespec = package_typespec_map.at(type_name);
                        uhdm_trace("UHDM: Found package typespec for %s\n", type_name.c_str());
                        return get_width_from_typespec(pkg_typespec, inst);
                    }
                    
                    // Try with package:: prefix (in case of qualified name)
                    size_t colonPos = type_name.find("::");
                    if (colonPos != std::string::npos) {
                        if (package_typespec_map.count(type_name)) {
                            const UHDM::typespec* pkg_typespec = package_typespec_map.at(type_name);
                            uhdm_trace("UHDM: Found package typespec for qualified name %s\n", type_name.c_str());
                            return get_width_from_typespec(pkg_typespec, inst);
                        }
                    }
                }
            }
        }
        
        // Check if this is an interface typespec
        if (typespec->UhdmType() == uhdminterface_typespec) {
            uhdm_trace("UHDM: Found interface_typespec, interface ports don't have a simple width\n");
            // Interface ports are special - they don't have a width
            // They represent a bundle of signals
            return -1;  // Special value to indicate interface type
        }

        // An `unsupported_typespec` is Surelog's stand-in for a size cast
        // whose size names something it could not bind -- `COUNT_NEXT_WIDTH'(count)`
        // or `UP_DOWN_VALUE_WIDTH'(0)` inside rggen_bit_field_counter's
        // calc_count_next, where those are the function's own localparams
        // (Surelog fabricates a net for the reference and leaves the cast's
        // typespec unresolved, carrying only the NAME).  ExprEval then fails
        // and the cast was sized ONE bit: `9'(count)` kept bit 0 of count and
        // the counter lost its current value.  Resolve the name ourselves:
        // the enclosing function's param_assign (walking the typespec's
        // parent chain), else the module's own parameter.
        if (typespec->UhdmType() == uhdmunsupported_typespec) {
            std::string nm = std::string(typespec->VpiName());
            if (!nm.empty()) {
                const UHDM::any* p = typespec->VpiParent();
                while (p && p->UhdmType() != uhdmfunction && p->UhdmType() != uhdmtask)
                    p = p->VpiParent();
                if (p) {
                    auto tf = any_cast<const UHDM::task_func*>(p);
                    if (tf->Param_assigns())
                        for (auto pa : *tf->Param_assigns()) {
                            if (!pa->Lhs() || !pa->Rhs() || std::string(pa->Lhs()->VpiName()) != nm) continue;
                            RTLIL::SigSpec v = import_expression(any_cast<const UHDM::expr*>(pa->Rhs()));
                            if (v.is_fully_const() && v.as_int() > 0) {
                                uhdm_trace("UHDM: unsupported_typespec '%s' = function localparam %d\n", nm.c_str(), v.as_int());
                                return v.as_int();
                            }
                        }
                }
                // A typespec SHARED across instances (read_uhdm's elaborator
                // does not uniquify typespecs) has no parent chain back to the
                // function; the function being inlined has bound its own
                // localparams in func_param_binds_.
                if (!func_param_binds_.empty()) {
                    auto it = func_param_binds_.back().find(nm);
                    if (it != func_param_binds_.back().end() && it->second.is_fully_const() &&
                        it->second.as_int() > 0) {
                        uhdm_trace("UHDM: unsupported_typespec '%s' = bound function localparam %d\n",
                                   nm.c_str(), it->second.as_int());
                        return it->second.as_int();
                    }
                }
                RTLIL::IdString pid = uid(RTLIL::escape_id(nm));
                if (module && module->parameter_default_values.count(pid) &&
                    module->parameter_default_values.at(pid).size() > 0) {
                    int w = module->parameter_default_values.at(pid).as_int();
                    if (w > 0) {
                        uhdm_trace("UHDM: unsupported_typespec '%s' = module parameter %d\n", nm.c_str(), w);
                        return w;
                    }
                }
            }
        }
        // An ARRAY of interface ports (`myif.man m [N]`): the typespec is an
        // array_typespec wrapping an interface_typespec.  Return -N so
        // import_port creates per-element wires m[0..N-1].<sig> for EVERY
        // modport signal.  Without this the array isn't detected (-1 single
        // interface) and req/rsp/clk/rst are created SCALAR (\man.req), which
        // mismatches the per-element connections (degu SoC demux's man[IFN]).
        if (typespec->UhdmType() == uhdmarray_typespec) {
            auto at = any_cast<const UHDM::array_typespec*>(typespec);
            bool elem_is_iface = false;
            if (at->Elem_typespec() && at->Elem_typespec()->Actual_typespec())
                elem_is_iface = at->Elem_typespec()->Actual_typespec()->UhdmType()
                                == uhdminterface_typespec;
            if (elem_is_iface) {
                int n = 1;
                if (at->Ranges()) {
                    for (auto r : *at->Ranges()) {
                        int l = 0, rr = 0;
                        if (r->Left_expr()) {
                            auto s = import_expression(r->Left_expr());
                            if (s.is_fully_const()) l = s.as_const().as_int();
                        }
                        if (r->Right_expr()) {
                            auto s = import_expression(r->Right_expr());
                            if (s.is_fully_const()) rr = s.as_const().as_int();
                        }
                        n *= std::abs(l - rr) + 1;
                    }
                }
                if (n < 1) n = 1;
                uhdm_trace("UHDM: interface-array typespec, %d element(s) -> width %d\n", n, -n);
                return -n;
            }
        }

        // Check if this is an enum typespec - need to get the base type
        if (typespec->UhdmType() == uhdmenum_typespec) {
            uhdm_trace("UHDM: Found enum_typespec, getting base type\n");
            if (auto enum_typespec = dynamic_cast<const UHDM::enum_typespec*>(typespec)) {
                // Get the base typespec - this defines the actual width
                const any* base_typespec = enum_typespec->Base_typespec();
                
                if (base_typespec) {
                    uhdm_trace("UHDM: Found base typespec for enum (type=%d)\n", base_typespec->UhdmType());
                    // Check if base_typespec is a ref_typespec that needs special handling
                    if (base_typespec->UhdmType() == uhdmref_typespec) {
                        auto base_ref = dynamic_cast<const UHDM::ref_typespec*>(base_typespec);
                        if (base_ref) {
                            uhdm_trace("UHDM: Base is a ref_typespec, name=%s\n", std::string(base_ref->VpiName()).c_str());
                            // Try to get the Actual typespec
                            if (base_ref->Actual_typespec()) {
                                uhdm_trace("UHDM: ref_typespec has Actual_typespec\n");
                            } else {
                                uhdm_trace("UHDM: ref_typespec has NO Actual_typespec\n");
                            }
                        }
                    }
                    return get_width_from_typespec(base_typespec, inst);
                } else {
                    // No explicit base type means default int type (32 bits in SystemVerilog)
                    uhdm_trace("UHDM: No base typespec for enum, defaulting to 32 bits\n");
                    return 32;
                }
            }
        }
        
        // For ref_typespec without Actual, don't call ExprEval::size as it may crash
        if (typespec->UhdmType() == uhdmref_typespec) {
            if (mode_debug) {
                UHDM::decompile(typespec);
                uhdm_trace("UHDM: ref_typespec without actual - defaulting to width 32 (int)\n");
            }
            return 32;
        }

        // Handle built-in integer types with known widths
        // `real` is 64 bits and `shortreal` 32 (LRM 6.12): `$bits(T)` with a
        // type parameter defaulting to `real` measured 32 (sv-tests
        // parameter_type; read_slang gives 64).  Only the WIDTH is meaningful
        // here -- a real variable is not synthesizable, a real CONSTANT folds.
        if (typespec->UhdmType() == uhdmreal_typespec) return 64;
        if (typespec->UhdmType() == uhdmshort_real_typespec) return 32;
        if (typespec->UhdmType() == uhdmbyte_typespec) return 8;
        if (typespec->UhdmType() == uhdmshort_int_typespec) return 16;
        if (typespec->UhdmType() == uhdmint_typespec) return 32;
        if (typespec->UhdmType() == uhdminteger_typespec) return 32;
        if (typespec->UhdmType() == uhdmlong_int_typespec) return 64;

        // Handle array_typespec (unpacked-array typedef like
        // `ptab_dat_t iP [4]`): the flat total width is
        // `element_width * product(ranges)`.  Without this case
        // `ExprEval::size()` returns only the element width, leaving
        // the flat port wire too narrow.
        if (typespec->UhdmType() == uhdmarray_typespec) {
            auto ats = dynamic_cast<const UHDM::array_typespec*>(typespec);
            if (ats) {
                int elem_width = 1;
                if (auto et = ats->Elem_typespec()) {
                    if (auto a = et->Actual_typespec())
                        elem_width = get_width_from_typespec(a, inst);
                }
                int range_total = 1;
                if (ats->Ranges()) {
                    // Force folding — an unpacked dimension is compile-time
                    // constant, but its bound is usually an OPERATION over a
                    // parameter (`[N-1:0]`), which import_operation leaves
                    // unfolded outside loop/function/generate contexts.  The
                    // range then contributed 1 and the port came out ONE
                    // ELEMENT wide (CVA6 hpdcache_mem_resp_demux's
                    // `output resp_t mem_resp_o [N-1:0]`: 69 instead of 138).
                    // Same guard the packed_array_typespec case below and
                    // import_port already use.
                    bool saved_fcf = force_const_fold;
                    force_const_fold = true;
                    for (auto r : *ats->Ranges()) {
                        if (r->Left_expr() && r->Right_expr()) {
                            RTLIL::SigSpec lspec = import_expression(r->Left_expr());
                            RTLIL::SigSpec rspec = import_expression(r->Right_expr());
                            if (lspec.is_fully_const() && rspec.is_fully_const()) {
                                int l = lspec.as_int();
                                int rv = rspec.as_int();
                                range_total *= std::abs(l - rv) + 1;
                            }
                        }
                    }
                    force_const_fold = saved_fcf;
                }
                int total = elem_width * range_total;
                uhdm_trace("UHDM: array_typespec: elem_w=%d, range_total=%d, total=%d\n",
                    elem_width, range_total, total);
                return total;
            }
        }

        // Handle packed_array_typespec: width = element_width * product(ranges).
        // ExprEval::size() returns only the range count for these typespecs,
        // so it would report 2 for `u [0:1]` instead of `2 * sizeof(u)`.
        if (typespec->UhdmType() == uhdmpacked_array_typespec) {
            auto pa = dynamic_cast<const UHDM::packed_array_typespec*>(typespec);
            if (pa) {
                int elem_width = 1;
                if (auto et = pa->Elem_typespec()) {
                    if (auto a = et->Actual_typespec())
                        elem_width = get_width_from_typespec(a, inst);
                    else if (!et->VpiName().empty() &&
                             package_typespec_map.count(std::string(et->VpiName())))
                        elem_width = get_width_from_typespec(
                            package_typespec_map.at(std::string(et->VpiName())), inst);
                }
                int range_total = 1;
                if (pa->Ranges()) {
                    // Force folding: a packed dimension is compile-time
                    // constant by definition, but its bound is often an
                    // OPERATION over parameters (`[DEPTH-1:0]`), which
                    // import_operation leaves unfolded outside
                    // loop/function/generate contexts — the range then
                    // silently contributes 1 and the array collapses to a
                    // single element.  Same guard import_port already uses.
                    bool saved_fcf = force_const_fold;
                    force_const_fold = true;
                    for (auto r : *pa->Ranges()) {
                        if (r->Left_expr() && r->Right_expr()) {
                            RTLIL::SigSpec lspec = import_expression(r->Left_expr());
                            RTLIL::SigSpec rspec = import_expression(r->Right_expr());
                            if (lspec.is_fully_const() && rspec.is_fully_const()) {
                                int l = lspec.as_int();
                                int rv = rspec.as_int();
                                range_total *= std::abs(l - rv) + 1;
                            }
                        }
                    }
                    force_const_fold = saved_fcf;
                }
                int total = elem_width * range_total;
                uhdm_trace("UHDM: packed_array_typespec: elem_w=%d, range_total=%d, total=%d\n",
                    elem_width, range_total, total);
                return total;
            }
        }

        // Handle union_typespec: width = width of widest member
        if (typespec->UhdmType() == uhdmunion_typespec) {
            auto union_ts = dynamic_cast<const UHDM::union_typespec*>(typespec);
            // A TAGGED union also carries its tag (LRM 7.3.2, tagged.cpp).
            TaggedLayout tl;
            if (union_ts && tagged_union_layout(union_ts, tl)) {
                uhdm_trace("UHDM: tagged union width = %d (tag %d + body %d)\n",
                           tl.width(), tl.tag_bits, tl.body);
                return tl.width();
            }
            if (union_ts && union_ts->Members()) {
                int max_width = 0;
                for (auto member : *union_ts->Members()) {
                    if (auto ref_ts = member->Typespec()) {
                        if (auto actual_ts = ref_ts->Actual_typespec()) {
                            int w = get_width_from_typespec(actual_ts, inst);
                            if (w > max_width) max_width = w;
                        }
                    }
                }
                if (max_width > 0) {
                    uhdm_trace("UHDM: union_typespec width = %d (widest member)\n", max_width);
                    return max_width;
                }
            }
        }

        // Handle struct_typespec: width = sum of member widths.  Without
        // this case `ExprEval::size()` returns the count of members (or
        // zero) instead of the total flattened bit width.  Recurses into
        // each member's typespec so nested arrays/structs are accounted
        // for (e.g. `struct { foo_t f [7]; }` is 7 * 8 = 56 bits).
        if (typespec->UhdmType() == uhdmstruct_typespec) {
            auto struct_ts = dynamic_cast<const UHDM::struct_typespec*>(typespec);
            if (struct_ts && struct_ts->Members()) {
                int total = 0;
                for (auto member : *struct_ts->Members()) {
                    if (auto ref_ts = member->Typespec()) {
                        if (auto actual_ts = ref_ts->Actual_typespec()) {
                            total += get_width_from_typespec(actual_ts, inst);
                        }
                    }
                }
                if (total > 0) {
                    uhdm_trace("UHDM: struct_typespec width = %d (sum of members)\n", total);
                    return total;
                }
            }
        }

        // Handle bit_typespec with Range (e.g. `bit [7:0]`): width = range size.
        if (typespec->UhdmType() == uhdmbit_typespec) {
            auto bit_ts = dynamic_cast<const UHDM::bit_typespec*>(typespec);
            if (bit_ts && bit_ts->Ranges() && !bit_ts->Ranges()->empty()) {
                int total = 1;
                for (auto r : *bit_ts->Ranges()) {
                    if (r->Left_expr() && r->Right_expr()) {
                        RTLIL::SigSpec ls = import_expression(r->Left_expr());
                        RTLIL::SigSpec rs = import_expression(r->Right_expr());
                        if (ls.is_fully_const() && rs.is_fully_const())
                            total *= std::abs(ls.as_int() - rs.as_int()) + 1;
                    }
                }
                uhdm_trace("UHDM: bit_typespec width = %d\n", total);
                return total;
            }
            // No range → single bit.
            return 1;
        }

        // Handle logic_typespec with a single Range and no Elem_typespec —
        // e.g. `logic [bus.DATA_WIDTH-1:0]` where the bounds are
        // expressions over interface parameters that `ExprEval::size()`
        // can't resolve from the AllModules tree.  Compute the width
        // ourselves by evaluating the Left/Right exprs (our
        // import_expression has the interface-param hier_path resolver
        // and folds the surrounding arithmetic when the module carries
        // `\dynports`).
        if (typespec->UhdmType() == uhdmlogic_typespec) {
            auto logic_ts_simple = dynamic_cast<const UHDM::logic_typespec*>(typespec);
            if (logic_ts_simple && logic_ts_simple->Elem_typespec() == nullptr &&
                logic_ts_simple->Ranges() && logic_ts_simple->Ranges()->size() == 1) {
                auto r = (*logic_ts_simple->Ranges())[0];
                if (r->Left_expr() && r->Right_expr()) {
                    bool saved_fcf = force_const_fold;
                    force_const_fold = true;
                    RTLIL::SigSpec ls = import_expression(r->Left_expr());
                    RTLIL::SigSpec rs = import_expression(r->Right_expr());
                    force_const_fold = saved_fcf;
                    if (ls.is_fully_const() && rs.is_fully_const()) {
                        // A `[size-1:0]` range with size==0 collapses to
                        // `[-1:0]`.  Verilog sizes a range as |msb-lsb|+1
                        // regardless of sign, so that is TWO bits — both
                        // Yosys's own `read_verilog` and `read_slang` produce
                        // `wire width 2 upto offset -1` for a port and give a
                        // packed struct member two bits as well.  Treating it
                        // as an elided zero-width field (which this used to
                        // do) makes us the odd one out: the wire disappears,
                        // and every `sig[0]` read of it then fails with "bit
                        // select index 0 is out of range" (CVA6's hpdcache
                        // arbiters, whose `parameter int unsigned N = 0`
                        // yields exactly this range).
                        int range_size = std::abs(ls.as_int() - rs.as_int()) + 1;
                        uhdm_trace("UHDM: logic_typespec simple range width = %d\n", range_size);
                        return range_size;
                    }
                }
            }
        }

        // Multi-dimensional `logic [A-1:0][B-1:0]` with no Elem_typespec: fold
        // every range through import_expression BEFORE consulting ExprEval.
        // ExprEval cannot see a GENERATE-SCOPE localparam, and rather than
        // flagging invalidValue it silently dropped that dimension: prim_lfsr's
        // gen_out_non_linear `typedef logic [NumSboxes-1:0][LfsrIdxDw-1:0]
        // matrix_col_t` sized 6 instead of 96, so every function local of that
        // type in the non-linear output layer held one column entry and the
        // PRINCE S-box input indices were garbage (aes_prng_clearing).
        if (typespec->UhdmType() == uhdmlogic_typespec) {
            auto lts_md = dynamic_cast<const UHDM::logic_typespec*>(typespec);
            if (lts_md && lts_md->Elem_typespec() == nullptr &&
                lts_md->Ranges() && lts_md->Ranges()->size() >= 2) {
                bool saved_fcf = force_const_fold;
                force_const_fold = true;
                long total = 1;
                bool ok = true;
                for (auto r : *lts_md->Ranges()) {
                    if (!r->Left_expr() || !r->Right_expr()) { ok = false; break; }
                    RTLIL::SigSpec l = import_expression(r->Left_expr());
                    RTLIL::SigSpec rr = import_expression(r->Right_expr());
                    if (!l.is_fully_const() || !rr.is_fully_const()) { ok = false; break; }
                    total *= (long)std::abs(l.as_int() - rr.as_int()) + 1;
                }
                force_const_fold = saved_fcf;
                if (ok && total > 0) {
                    uhdm_trace("UHDM: logic_typespec multi-range width = %ld\n", total);
                    return (int)total;
                }
            }
        }

        // Handle logic_typespec with Elem_typespec (e.g., reg8_t [0:3] → array of 8-bit elements)
        // ExprEval::size() only returns the outer range size, so we need to multiply by element width
        if (typespec->UhdmType() == uhdmlogic_typespec) {
            auto logic_ts = dynamic_cast<const UHDM::logic_typespec*>(typespec);
            if (logic_ts && logic_ts->Elem_typespec() != nullptr) {
                auto elem_ref = logic_ts->Elem_typespec();
                if (elem_ref->Actual_typespec()) {
                    const UHDM::typespec* elem_actual = elem_ref->Actual_typespec();
                    // Resolve a TYPE-PARAMETER element to the instance's
                    // binding first — `word_t [reqWords-1:0]` over an
                    // unresolved type param computed elem_width=1 and
                    // memctrl's data_read_req_word collapsed 512→8.
                    elem_actual = resolve_type_param_typespec(elem_actual, inst);
                    // Check if elem is itself a packed array (typedef alias case like reg2dim1_t)
                    // In that case, the range on this typespec is redundant and the elem already
                    // accounts for the full array dimensions
                    bool elem_is_packed_array = false;
                    if (elem_actual->UhdmType() == uhdmlogic_typespec) {
                        auto elem_logic = dynamic_cast<const UHDM::logic_typespec*>(elem_actual);
                        if (elem_logic && elem_logic->Elem_typespec() != nullptr) {
                            elem_is_packed_array = true;
                        }
                    }
                    if (elem_is_packed_array) {
                        // Typedef alias (`typedef reg8_t [0:3] reg2dim1_t`):
                        // Surelog DUPLICATES the outer range onto this
                        // typespec, so multiplying again double-counts.  But a
                        // GENUINE extra dimension over an array typedef
                        // (`row_t [0:1] UnitTypes` where row_t = ut_e [0:2])
                        // presents identically except the bounds DIFFER —
                        // compare this range against the element's own
                        // outermost range and only skip the multiply when
                        // they are the same (stamped_gen_param under-counted
                        // 12 -> 6 and every member offset shifted).
                        bool redundant = true;
                        auto elem_logic2 = dynamic_cast<const UHDM::logic_typespec*>(elem_actual);
                        // A different RANGE COUNT is already decisive: the
                        // alias duplicates the element's range list verbatim,
                        // so `pair_t [1:0][1:0] entry_t` (2 outer ranges over
                        // a 1-range element) is a genuine extension even
                        // though the first bounds coincide.
                        if (logic_ts->Ranges() && elem_logic2 &&
                            elem_logic2->Ranges() &&
                            logic_ts->Ranges()->size() !=
                                elem_logic2->Ranges()->size())
                            redundant = false;
                        if (redundant &&
                            logic_ts->Ranges() && !logic_ts->Ranges()->empty() &&
                            elem_logic2 && elem_logic2->Ranges() &&
                            !elem_logic2->Ranges()->empty()) {
                            auto ro = (*logic_ts->Ranges())[0];
                            auto ri = (*elem_logic2->Ranges())[0];
                            bool saved_fcf2 = force_const_fold;
                            force_const_fold = true;
                            RTLIL::SigSpec ol = import_expression(ro->Left_expr());
                            RTLIL::SigSpec orr = import_expression(ro->Right_expr());
                            RTLIL::SigSpec il = import_expression(ri->Left_expr());
                            RTLIL::SigSpec ir = import_expression(ri->Right_expr());
                            force_const_fold = saved_fcf2;
                            if (ol.is_fully_const() && orr.is_fully_const() &&
                                il.is_fully_const() && ir.is_fully_const() &&
                                (ol.as_int() != il.as_int() ||
                                 orr.as_int() != ir.as_int()))
                                redundant = false;
                        }
                        if (redundant) {
                            int total = get_width_from_typespec(elem_actual, inst);
                            uhdm_trace("UHDM: logic_typespec with packed-array Elem_typespec (typedef alias): total=%d\n", total);
                            return total;
                        }
                        // fall through: genuine extra dimension, multiply below
                    }
                    int elem_width = get_width_from_typespec(elem_actual, inst);
                    if (elem_width > 0 && logic_ts->Ranges() && !logic_ts->Ranges()->empty()) {
                        // EVERY range is a packed dimension over the element
                        // (`typedef pair_t [1:0][1:0] entry_t` = elem*2*2);
                        // multiplying only the first under-counted
                        // hpdcache_memctrl's hpdcache_data_entry_t.
                        int total = elem_width;
                        bool all_const = true;
                        for (auto range : *logic_ts->Ranges()) {
                            if (!range->Left_expr() || !range->Right_expr()) {
                                all_const = false;
                                break;
                            }
                            RTLIL::SigSpec left_spec = import_expression(range->Left_expr());
                            RTLIL::SigSpec right_spec = import_expression(range->Right_expr());
                            if (!left_spec.is_fully_const() ||
                                !right_spec.is_fully_const()) {
                                all_const = false;
                                break;
                            }
                            total *= abs(left_spec.as_int() -
                                         right_spec.as_int()) + 1;
                        }
                        if (all_const) {
                            uhdm_trace("UHDM: logic_typespec with Elem_typespec: elem_width=%d, ranges=%d, total=%d\n",
                                elem_width, (int)logic_ts->Ranges()->size(), total);
                            return total;
                        }
                    }
                }
            }
        }

        // Use UHDM::ExprEval to get the actual size of the typespec
        UHDM::ExprEval eval;
        bool invalidValue = false;
        
        // Call eval.size() like Surelog does
        // From Surelog: eval.size(typespec, invalidValue, context, nullptr, !sizeMode)
        uint64_t size = eval.size(typespec, invalidValue, inst, typespec, true);
        
        if (!invalidValue && size > 0) {
            uhdm_trace("UHDM: ExprEval returned size=%llu for typespec\n", (unsigned long long)size);
            return (int)size;
        } else {
            // ExprEval could not size it (ranges referencing conditional
            // localparams, e.g. fpnew_cast_multi's
            // `logic [0:NUM_INP_REGS][2:0][WIDTH-1:0]`).  Multiply the
            // ranges out ourselves with import_expression, which resolves
            // parameters through the importer's own machinery.
            const UHDM::VectorOfrange* rgs = nullptr;
            if (auto lts = dynamic_cast<const UHDM::logic_typespec*>(typespec)) {
                if (!lts->Elem_typespec()) rgs = lts->Ranges();
            } else if (auto bts = dynamic_cast<const UHDM::bit_typespec*>(typespec)) {
                rgs = bts->Ranges();
            }
            if (rgs && !rgs->empty()) {
                bool saved_fcf3 = force_const_fold;
                force_const_fold = true;
                long total = 1;
                bool ok = true;
                for (auto r : *rgs) {
                    if (!r->Left_expr() || !r->Right_expr()) { ok = false; break; }
                    RTLIL::SigSpec l = import_expression(r->Left_expr());
                    RTLIL::SigSpec rr = import_expression(r->Right_expr());
                    if (!l.is_fully_const() || !rr.is_fully_const()) { ok = false; break; }
                    total *= (long)std::abs(l.as_int() - rr.as_int()) + 1;
                }
                force_const_fold = saved_fcf3;
                if (ok && total > 0) {
                    uhdm_trace("UHDM: range-product fallback width=%ld\n", total);
                    return (int)total;
                }
            }
            uhdm_trace("UHDM: ExprEval failed or returned invalid size, defaulting to 1\n");
        }
        
    } catch (const std::exception& e) {
        uhdm_trace("UHDM: Exception in get_width_from_typespec: %s\n", e.what());
    } catch (...) {
        uhdm_trace("UHDM: Unknown exception in get_width_from_typespec\n");
    }
    
    return 1;  // Default to 1 bit
}

// Get source attribute string from UHDM object
std::string UhdmImporter::get_src_attribute(const any* uhdm_obj) {
    if (!uhdm_obj) return "";
    
    try {
        // Get the file name
        std::string filename;
        if (!uhdm_obj->VpiFile().empty()) {
            std::string full_path = std::string(uhdm_obj->VpiFile());
            // Extract just the filename from the path
            size_t last_slash = full_path.find_last_of("/\\");
            if (last_slash != std::string::npos) {
                filename = full_path.substr(last_slash + 1);
            } else {
                filename = full_path;
            }
        } else {
            return "";  // No file info available
        }
        
        // Get line and column information
        int line = uhdm_obj->VpiLineNo();
        int col = uhdm_obj->VpiColumnNo();
        int end_line = uhdm_obj->VpiEndLineNo();
        int end_col = uhdm_obj->VpiEndColumnNo();
        
        // Format the source attribute string
        return filename + ":" + std::to_string(line) + "." + std::to_string(col) + 
               "-" + std::to_string(end_line) + "." + std::to_string(end_col);
               
    } catch (...) {
        // If UHDM API access fails, return empty string
        return "";
    }
}

// Add source attribute to RTLIL object
// A STRING parameter's value is part of the specialised module's NAME
// (`$paramod\<mod>\MSG="..."`), and an RTLIL identifier may hold neither a
// space nor a control character: NVDLA's assertion wrappers pass a message
// string, and read_uhdm aborted with
//   Found control character or space (0x20) in string
//   '$paramod\nv_assert_no_x\severity_level=...\message="..."'
// on 7 of its blocks (NV_NVDLA_BDMA_csb, _cq, _load, _store, the BDMA FIFOs).
// Such a value is replaced by a digest of itself: the name stays valid and
// still distinguishes two instances with different strings.  The PARAMETER
// keeps its real value -- only the name is digested -- and every site that
// builds such a name calls this, so the module definition and the instance's
// cell type still agree.
std::string UhdmImporter::param_value_for_name(const std::string& value) {
    bool clean = true;
    for (unsigned char c : value)
        if (c <= 0x20 || c == 0x7f || c == '\\' || c == '"') { clean = false; break; }
    if (clean) return value;
    uint64_t h = 1469598103934665603ULL;        // FNV-1a over the whole value
    for (unsigned char c : value) { h ^= c; h *= 1099511628211ULL; }
    char buf[32];
    snprintf(buf, sizeof(buf), "str%016llx", (unsigned long long)h);
    return std::string(buf);
}

void UhdmImporter::add_src_attribute(dict<RTLIL::IdString, RTLIL::Const>& attributes, const any* uhdm_obj) {
    std::string src = get_src_attribute(uhdm_obj);
    if (!src.empty()) {
        attributes[ID::src] = RTLIL::Const(src);
    }
}

// Copy the attributes written on a declaration --
//     (* no_rw_check, ram_style = "block" *) reg [31:0] banks_0 [0:1023];
// -- onto an RTLIL object's attributes, as read_verilog and read_slang do.
// Surelog hangs them on the object that carries the declaration: for an
// unpacked array that is the array_net / array_var itself OR the element
// logic_net / logic_var it wraps (the VexRiscv I-cache banks arrive on the
// element net), so both are consulted.
//
// A memory that loses them is treated differently by yosys's own passes:
// memory_dff marks a read-during-write collision on a `no_rw_check` memory as
// don't-care (RD_COLLISION_X_MASK), so against the read_slang netlist the
// miter had a FREE value on one side and the old word on ours, and the LiteX /
// VexRiscv `InstructionCache` row read `differs` on a design whose
// co-simulation agreed on every cycle.
void UhdmImporter::import_attributes(dict<RTLIL::IdString, RTLIL::Const>& attributes, const any* uhdm_obj) {
    if (!uhdm_obj) return;
    auto copy = [&](const UHDM::VectorOfattribute* attrs) {
        if (!attrs) return;
        for (auto attr : *attrs) {
            std::string name = std::string(attr->VpiName());
            if (name.empty()) continue;
            attributes[uid(RTLIL::escape_id(name))] = import_attribute_value(attr);
        }
    };
    if (auto an = any_cast<const array_net*>(uhdm_obj)) {
        copy(an->Attributes());
        if (an->Nets())
            for (auto n : *an->Nets()) copy(n->Attributes());
    } else if (auto av = any_cast<const array_var*>(uhdm_obj)) {
        copy(av->Attributes());
        if (av->Variables())
            for (auto v : *av->Variables()) copy(v->Attributes());
    } else if (auto n = any_cast<const net*>(uhdm_obj)) {
        copy(n->Attributes());
    } else if (auto v = any_cast<const variables*>(uhdm_obj)) {
        copy(v->Attributes());
    }
}

// Get unique cell name by checking if it already exists
RTLIL::IdString UhdmImporter::get_unique_cell_name(const std::string& base_name) {
    RTLIL::IdString cell_name = uid(RTLIL::escape_id(base_name));
    int suffix = 1;
    while (module->cells_.count(cell_name)) {
        suffix++;
        std::string unique_name = base_name + "_" + std::to_string(suffix);
        cell_name = uid(RTLIL::escape_id(unique_name));
    }
    return cell_name;
}

// Import generate scopes (generate blocks)
void UhdmImporter::import_generate_scopes(const module_inst* uhdm_module) {
    // Check for GenScopeArray which contains generate blocks
    if (uhdm_module->Gen_scope_arrays()) {
        uhdm_trace("UHDM: Found %d generate scope arrays\n", (int)uhdm_module->Gen_scope_arrays()->size());
        for (auto gen_array : *uhdm_module->Gen_scope_arrays()) {
            if (!gen_array) {
                uhdm_trace("UHDM: Skipping null generate scope array\n");
                continue;
            }
            // Check if VpiName() is valid before using it
            std::string_view name_view = gen_array->VpiName();
            if (name_view.empty()) {
                uhdm_trace("UHDM: Generate scope array has empty name, skipping\n");
                continue;
            }
            std::string gen_name = std::string(name_view);
            uhdm_trace("UHDM: Processing generate scope array: %s\n", gen_name.c_str());
            
            // Process each generate scope in the array
            if (gen_array->Gen_scopes()) {
                uhdm_trace("UHDM: Found %d generate scopes in array %s\n", (int)gen_array->Gen_scopes()->size(), gen_name.c_str());
                for (auto gen_scope : *gen_array->Gen_scopes()) {
                    if (!gen_scope) {
                        uhdm_trace("UHDM: Skipping null generate scope\n");
                        continue;
                    }
                    import_gen_scope(gen_scope);
                }
            } else {
                uhdm_trace("UHDM: No generate scopes found in array %s\n", gen_name.c_str());
            }
        }
    } else {
        uhdm_trace("UHDM: No generate scope arrays found in module\n");
    }
}

// Import a single generate scope

// Names a generate scope's own processes ASSIGN.  A gen-scope variable /
// net declaration initializer (`reg [7:0] r = 8'h00;`) must become an `\init`
// ATTRIBUTE when a process also drives it, exactly like the module-scope path
// -- emitting a `connect` instead makes the constant a SECOND driver that
// `opt` resolves in favour of the constant, deleting the flop and every cell
// behind it.  Alex Forencich's verilog-axis / -ethernet / -pcie declare every
// register that way inside `generate`, so `axis_register` came out with ZERO
// cells and ~280 of 301 co-sim cycles diverged.
// A gen-scope net that NO process writes (`integer x = -1;` used as a
// constant) still needs the connect, or it is undriven and reads X.
static void collect_gen_proc_written(const UHDM::any* stmt,
                                     std::set<std::string>& out) {
    if (!stmt) return;
    auto name_of = [&](const UHDM::any* lhs) {
        if (!lhs) return;
        std::string n = std::string(lhs->VpiName());
        if (auto br = n.find('['); br != std::string::npos) n = n.substr(0, br);
        if (auto d = n.rfind('.'); d != std::string::npos) n = n.substr(d + 1);
        if (!n.empty()) out.insert(n);
    };
    switch (stmt->VpiType()) {
    case vpiAssignment:
        name_of(any_cast<const UHDM::assignment*>(stmt)->Lhs());
        break;
    case vpiAssignStmt:
        name_of(any_cast<const UHDM::assign_stmt*>(stmt)->Lhs());
        break;
    case vpiBegin:
        if (auto bg = any_cast<const UHDM::begin*>(stmt))
            if (auto ss = bg->Stmts())
                for (auto x : *ss) collect_gen_proc_written(x, out);
        break;
    case vpiNamedBegin:
        if (auto nb = any_cast<const UHDM::named_begin*>(stmt))
            if (auto ss = nb->Stmts())
                for (auto x : *ss) collect_gen_proc_written(x, out);
        break;
    case vpiIf:
        collect_gen_proc_written(any_cast<const UHDM::if_stmt*>(stmt)->VpiStmt(), out);
        break;
    case vpiIfElse: {
        auto ie = any_cast<const UHDM::if_else*>(stmt);
        collect_gen_proc_written(ie->VpiStmt(), out);
        collect_gen_proc_written(ie->VpiElseStmt(), out);
        break;
    }
    case vpiCase:
        if (auto items = any_cast<const UHDM::case_stmt*>(stmt)->Case_items())
            for (auto it : *items)
                collect_gen_proc_written(any_cast<const UHDM::case_item*>(it)->Stmt(), out);
        break;
    case vpiFor:
        collect_gen_proc_written(any_cast<const UHDM::for_stmt*>(stmt)->VpiStmt(), out);
        break;
    case vpiWhile:
        collect_gen_proc_written(any_cast<const UHDM::while_stmt*>(stmt)->VpiStmt(), out);
        break;
    case vpiEventControl:
        collect_gen_proc_written(any_cast<const UHDM::event_control*>(stmt)->Stmt(), out);
        break;
    default:
        break;
    }
}

void UhdmImporter::import_gen_scope(const gen_scope* uhdm_scope) {
    if (!uhdm_scope) return;
    current_scope = uhdm_scope;
    std::string scope_name = std::string(uhdm_scope->VpiName());
    std::string full_name = std::string(uhdm_scope->VpiFullName());
    
    // If VpiName is empty, extract from full name
    if (scope_name.empty() && !full_name.empty()) {
        // Extract the part after the last dot
        size_t last_dot = full_name.rfind('.');
        if (last_dot != std::string::npos) {
            scope_name = full_name.substr(last_dot + 1);
        } else {
            // No dot found, use everything after @ if present
            size_t at_pos = full_name.rfind('@');
            if (at_pos != std::string::npos) {
                scope_name = full_name.substr(at_pos + 1);
            } else {
                scope_name = full_name;
            }
        }
    }
    
    uhdm_trace("UHDM: Importing generate scope: %s (full: %s)\n", scope_name.c_str(), full_name.c_str());
    
    // Push this scope onto the stack
    gen_scope_stack.push_back(scope_name);
    uhdm_trace("UHDM: Pushed scope '%s', stack depth: %zu, full path: %s\n", 
        scope_name.c_str(), gen_scope_stack.size(), get_current_gen_scope().c_str());

    // Which of this scope's own nets/variables a process in it drives -- see
    // gen_scope_proc_written.  Saved/restored so a nested generate scope does
    // not lose its parent's set.
    std::set<std::string> saved_gen_written;
    saved_gen_written.swap(gen_scope_proc_written);
    if (uhdm_scope->Process())
        for (auto pr : *uhdm_scope->Process())
            if (auto ps = dynamic_cast<const UHDM::process_stmt*>(pr))
                collect_gen_proc_written(ps->Stmt(), gen_scope_proc_written);
    
    // An interface INSTANCE declared in this generate scope with ports of
    // its own: `bus_if to_sbuff (.clk(from_dpe.clk), .rst(from_dpe.rst));`
    // inside `for (genvar p ...) begin : g_out` (wireguard-fpga dpe_demux).
    // Its member wires `g_out[p].to_sbuff.<m>` are created on demand when a
    // child is connected to it, but its own PORT connections were imported
    // only for module-scope instances (import_interface_instances), so the
    // child's clk/rst came out undriven.  Connect each port's wire to its
    // actual here; the child's connection finds the same wire in name_map.
    if (uhdm_scope->Interfaces()) {
        std::string gs = get_current_gen_scope();
        for (auto ii : *uhdm_scope->Interfaces()) {
            if (!ii->Ports()) continue;
            std::string iname = std::string(ii->VpiName());
            if (iname.empty()) continue;
            for (auto p : *ii->Ports()) {
                const UHDM::any* hc = p->High_conn();
                std::string pn = std::string(p->VpiName());
                if (!hc || pn.empty()) continue;
                if (p->Typespec() && p->Typespec()->Actual_typespec() &&
                    p->Typespec()->Actual_typespec()->UhdmType() == uhdminterface_typespec)
                    continue;  // an interface-typed port carries no signal
                if (hc->UhdmType() == uhdmref_obj)
                    if (auto a = any_cast<const UHDM::ref_obj*>(hc)->Actual_group())
                        if (a->UhdmType() == uhdminterface_inst ||
                            a->UhdmType() == uhdminterface_array ||
                            a->UhdmType() == uhdmmodport)
                            continue;
                auto he = dynamic_cast<const UHDM::expr*>(hc);
                if (!he) continue;
                RTLIL::SigSpec hv = import_expression(he);
                if (hv.empty()) continue;
                std::string wn = (gs.empty() ? iname : gs + "." + iname) + "." + pn;
                RTLIL::Wire* w = name_map.count(wn) ? name_map[wn]
                                                    : module->wire(RTLIL::escape_id(wn));
                if (!w) {
                    int pw = 0;
                    if (auto lc = p->Low_conn())
                        if (lc->UhdmType() == uhdmref_obj)
                            if (auto a = any_cast<const UHDM::ref_obj*>(lc)->Actual_group())
                                pw = get_width(a, current_instance);
                    if (pw <= 0) pw = hv.size();
                    w = create_wire(wn, pw);
                    add_src_attribute(w->attributes, p);
                }
                name_map[wn] = w;
                RTLIL::SigSpec v = hv;
                if (v.size() < w->width) v.extend_u0(w->width);
                else if (v.size() > w->width) v = v.extract(0, w->width);
                module->connect(RTLIL::SigSpec(w), v);
                uhdm_trace("UHDM: gen-scope interface %s port %s <- %s\n",
                           wn.c_str(), pn.c_str(), log_signal(v));
            }
        }
    }

    // Import nets declared in the generate scope
    if (uhdm_scope->Nets()) {
        uhdm_trace("UHDM: Found %d nets in generate scope\n", (int)uhdm_scope->Nets()->size());
        for (auto net : *uhdm_scope->Nets()) {
            std::string net_name = std::string(net->VpiName());
            std::string full_gen_path = get_current_gen_scope();
            std::string hierarchical_name = full_gen_path + "." + net_name;
            int width = get_width(net, current_instance);
            
            // Check if we already have this wire with the hierarchical name
            if (!name_map.count(hierarchical_name)) {
                RTLIL::Wire* w = create_wire(hierarchical_name, width);
                wire_map[net] = w;
                // Map the full hierarchical name
                name_map[hierarchical_name] = w;
                uhdm_trace("UHDM: Created wire '%s' (width=%d) for generate scope net\n", hierarchical_name.c_str(), width);
            }
        }
    }
    
    // Arrays whose ELEMENTS are written by continuous assigns anywhere in
    // this scope's subtree (`assign clmul_and_stage[i] = ...` in unrolled
    // generate-for children).  Such an array must NOT become a $memory: a
    // memory write needs a process ($memwr), so the cont_assign writes were
    // silently mis-lowered onto memrd DATA wires and every read returned 0
    // (Pavona ibex_alu's clmul/CRC stage arrays — the whole tree read 0).
    std::set<std::string> cont_elem_written;
    // Arrays whose ELEMENTS are written by INSTANCE outputs within THIS
    // scope's subtree (`.rd_data_o(tmatch_value_q[i])`).  Computed locally
    // here rather than reusing the member inst_elem_written_arrays, because
    // the nested ibex_csr/ibex_counter module imports triggered by these
    // very instances clear that member before this scope's arrays are
    // materialized (tmatch_value_q then wrongly became a $memory).
    std::set<std::string> scope_inst_elem_written;
    {
        std::function<void(const UHDM::gen_scope*)> scan =
            [&](const UHDM::gen_scope* gs) {
                if (!gs) return;
                if (gs->Cont_assigns())
                    for (auto ca : *gs->Cont_assigns())
                        if (ca->Lhs())
                            collect_elem_select_bases(ca->Lhs(), cont_elem_written);
                if (gs->Modules())
                    for (auto mi : *gs->Modules())
                        if (mi->Ports())
                            for (auto p : *mi->Ports())
                                // element selects, also inside a concat
                                // actual (`{state_done_buf[1], state_done_buf[0]}`)
                                collect_elem_select_bases(p->High_conn(),
                                                          scope_inst_elem_written);
                if (gs->Gen_scope_arrays())
                    for (auto gsa : *gs->Gen_scope_arrays())
                        if (gsa->Gen_scopes())
                            for (auto g : *gsa->Gen_scopes()) scan(g);
            };
        scan(uhdm_scope);
    }

    // Arrays this scope's own processes index at a RUNTIME address, on either
    // side (`fifo[wr_ptr] <= d`, `q <= fifo[rd_ptr]`).  Such an array is a
    // MEMORY; the Array_nets loop below used to materialise per-element wires
    // unconditionally, so a memory declared inside `generate` came out as N
    // undriven wires and the module was EMPTY (verilog-pcie dma_ram_demux:
    // 4096 undriven, dma_if_pcie_us: 19968).
    std::set<std::string> gen_scope_dyn_indexed;
    // Arrays an always block of THIS scope reads or writes AS A WHOLE
    // (`raReg <= ra` in RSD BlockMultiPortRAM's `if (WRITE_NUM > 1)` arm):
    // the scope-whole check below looked at the scope's cont_assigns and
    // instance actuals only, so the array became a $memory that the
    // whole-array write could not drive (a stray 1-bit `genblk1.raReg`
    // wire took the write, every $memrd of it returned X).  The exact
    // ref_obj is the whole-array use; a bit_select / var_select / part_select
    // is an element access and is skipped here (they derive from ref_obj).
    // Only CLOCKED processes count: an always_comb that writes the array
    // whole (`acc = '{default: '0}` + per-element chaining, ibex_alu's
    // bitcnt tree in test/genscope_comb_arrays) keeps the comb-only
    // per-element path, which the whole-accessed flat wire would break.
    std::set<std::string> gen_scope_whole_in_proc;
    bool scan_in_clocked = false;
    {
        std::function<void(const UHDM::any*)> scan_dyn = [&](const UHDM::any* n) {
            if (!n) return;
            if (n->UhdmType() == uhdmref_obj) {
                std::string b = std::string(any_cast<const UHDM::ref_obj*>(n)->VpiName());
                if (!b.empty() && scan_in_clocked) gen_scope_whole_in_proc.insert(b);
                return;
            }
            if (n->VpiType() == vpiBitSelect) {
                auto bs = any_cast<const bit_select*>(n);
                if (bs->VpiIndex() && offset_is_dynamic(bs->VpiIndex())) {
                    std::string b = std::string(bs->VpiName());
                    if (!b.empty()) gen_scope_dyn_indexed.insert(b);
                }
            } else if (n->VpiType() == vpiVarSelect) {
                auto vs = any_cast<const var_select*>(n);
                if (vs->Exprs() && !vs->Exprs()->empty() &&
                    offset_is_dynamic((*vs->Exprs())[0])) {
                    std::string b = std::string(vs->VpiName());
                    if (!b.empty()) gen_scope_dyn_indexed.insert(b);
                }
            }
            if (auto op = dynamic_cast<const UHDM::operation*>(n)) {
                if (op->Operands())
                    for (auto o : *op->Operands()) scan_dyn(o);
                return;
            }
            switch (n->VpiType()) {
            case vpiAssignment: case vpiAssignStmt:
                if (auto a = any_cast<const UHDM::assignment*>(n)) {
                    scan_dyn(a->Lhs());
                    scan_dyn(a->Rhs());
                }
                break;
            case vpiBegin:
                if (auto bg = any_cast<const UHDM::begin*>(n))
                    if (auto ss = bg->Stmts()) for (auto x : *ss) scan_dyn(x);
                break;
            case vpiNamedBegin:
                if (auto nb = any_cast<const UHDM::named_begin*>(n))
                    if (auto ss = nb->Stmts()) for (auto x : *ss) scan_dyn(x);
                break;
            case vpiIf:
                scan_dyn(any_cast<const UHDM::if_stmt*>(n)->VpiStmt());
                break;
            case vpiIfElse: {
                auto ie = any_cast<const UHDM::if_else*>(n);
                scan_dyn(ie->VpiCondition());
                scan_dyn(ie->VpiStmt());
                scan_dyn(ie->VpiElseStmt());
                break;
            }
            case vpiCase:
                if (auto items = any_cast<const UHDM::case_stmt*>(n)->Case_items())
                    for (auto it : *items)
                        scan_dyn(any_cast<const UHDM::case_item*>(it)->Stmt());
                break;
            case vpiFor:
                scan_dyn(any_cast<const UHDM::for_stmt*>(n)->VpiStmt());
                break;
            case vpiEventControl:
                scan_dyn(any_cast<const UHDM::event_control*>(n)->Stmt());
                break;
            default:
                break;
            }
        };
        if (uhdm_scope->Process())
            for (auto pr : *uhdm_scope->Process())
                if (auto ps = dynamic_cast<const UHDM::process_stmt*>(pr)) {
                    scan_in_clocked = false;
                    if (auto al = dynamic_cast<const UHDM::always*>(ps)) {
                        if (al->VpiAlwaysType() == vpiAlwaysFF) scan_in_clocked = true;
                        else if (auto ec = dynamic_cast<const UHDM::event_control*>(ps->Stmt()))
                            if (auto cond = dynamic_cast<const UHDM::operation*>(ec->VpiCondition())) {
                                std::function<bool(const UHDM::operation*)> edged =
                                    [&](const UHDM::operation* o) -> bool {
                                    if (!o) return false;
                                    if (o->VpiOpType() == vpiPosedgeOp || o->VpiOpType() == vpiNegedgeOp) return true;
                                    if (o->Operands())
                                        for (auto x : *o->Operands())
                                            if (edged(dynamic_cast<const UHDM::operation*>(x))) return true;
                                    return false;
                                };
                                scan_in_clocked = edged(cond);
                            }
                    }
                    scan_dyn(ps->Stmt());
                }
    }

    // Unpacked-array NETS declared in the generate scope (`pmp_cfg_t
    // pmp_cfg [PMPNumRegions];` inside g_pmp_registers) — these live in
    // Array_nets(), which this path never imported: element references
    // (`.rd_data_o(pmp_cfg[i])` instance actuals, `pmp_cfg[i].lock` field
    // reads) then found no wire at all — ibex_cs_registers' per-region CSR
    // outputs imported as constant X.  Create per-element wires under the
    // BARE element names (in-scope references use bare names), plus the
    // hierarchical alias.
    if (uhdm_scope->Array_nets()) {
        for (auto an : *uhdm_scope->Array_nets()) {
            std::string an_name = std::string(an->VpiName());
            int asize = 0, alow = 0, ew = 0;
            if (an->Ranges() && !an->Ranges()->empty()) {
                auto r0 = (*an->Ranges())[0];
                RTLIL::SigSpec l = import_expression(any_cast<const expr*>(r0->Left_expr()));
                RTLIL::SigSpec r = import_expression(any_cast<const expr*>(r0->Right_expr()));
                if (l.is_fully_const() && r.is_fully_const()) {
                    int lv = l.as_const().as_int(), rv = r.as_const().as_int();
                    asize = std::abs(lv - rv) + 1;
                    alow = std::min(lv, rv);
                }
            }
            if (an->Nets() && !an->Nets()->empty())
                ew = get_width((*an->Nets())[0], current_instance);
            // Name the memory after the SCOPE: the generate is replicated, so
            // two iterations would otherwise collide on one bare memory.
            // resolve_mem_id() maps the bare select names back to it.
            bool an_is_mem = asize > 0 && ew > 0 &&
                gen_scope_dyn_indexed.count(an_name) &&
                !cont_elem_written.count(an_name) &&
                !scope_inst_elem_written.count(an_name) &&
                !inst_elem_written_arrays.count(an_name) &&
                !async_reset_filled_arrays.count(an_name) &&
                !comb_only_arrays.count(an_name);
            if (an_is_mem) {
                std::string gsp = get_current_gen_scope();
                std::string mem_name = gsp.empty() ? an_name : gsp + "." + an_name;
                uhdm_trace("UHDM: Gen-scope array_net '%s' is dynamically indexed — "
                    "memory '%s' (n=%d, w=%d)\n", an_name.c_str(),
                    mem_name.c_str(), asize, ew);
                create_memory_from_array(an, mem_name);
                continue;
            }
            if (asize > 0 && ew > 0) {
                uhdm_trace("UHDM: Gen-scope array_net '%s' — per-element wires "
                    "(n=%d, w=%d)\n", an_name.c_str(), asize, ew);
                std::string gs_path = get_current_gen_scope();
                // Used WHOLE in this scope (a whole assignment pattern, or the
                // array as an unpacked-array port actual)?  Then also build a
                // scoped flat wire the element wires alias (elem0@LSB).
                bool an_whole = false;
                {
                    // EXACT ref_obj only (a bit_select is a ref_obj subclass).
                    auto ref_named = [&](const UHDM::any* a) -> bool {
                        if (!a || a->UhdmType() != uhdmref_obj) return false;
                        return std::string(any_cast<const UHDM::ref_obj*>(a)->VpiName()) == an_name;
                    };
                    if (uhdm_scope->Cont_assigns())
                        for (auto ca : *uhdm_scope->Cont_assigns())
                            if (ref_named(ca->Lhs()) || ref_named(ca->Rhs())) { an_whole = true; break; }
                    if (!an_whole && uhdm_scope->Modules())
                        for (auto mi2 : *uhdm_scope->Modules()) {
                            if (mi2->Ports())
                                for (auto pt : *mi2->Ports())
                                    if (ref_named(pt->High_conn())) { an_whole = true; break; }
                            if (an_whole) break;
                        }
                }
                RTLIL::Wire* flat = nullptr;
                if (an_whole && an->Ranges() && an->Ranges()->size() == 1) {
                    std::string fname = gs_path.empty() ? an_name : gs_path + "." + an_name;
                    RTLIL::IdString fid = uid(RTLIL::escape_id(fname));
                    flat = module->wire(fid);
                    if (!flat) {
                        flat = module->addWire(fid, asize * ew);
                        add_src_attribute(flat->attributes, an);
                    }
                    name_map[an_name] = flat;
                    if (!gs_path.empty()) name_map[fname] = flat;
                }
                for (int i = 0; i < asize; i++) {
                    std::string ename = an_name + "[" + std::to_string(alow + i) + "]";
                    // SCOPE-QUALIFIED id: in a generate FOR loop (OpenTitan
                    // acc_alu_bignum's `g_flag_groups[i]` with `flags_t
                    // flags_d_mux_in [NFlagsSrcs]`) the bare `\arr[k]` wire was
                    // created by the first iteration and silently REUSED by the
                    // next (the name_map alias was only set on creation), so
                    // every iteration's assign drove iteration 0's elements —
                    // conflicting drivers — and the later iterations' element
                    // reads saw iteration 0.
                    std::string wname = gs_path.empty() ? ename : gs_path + "." + ename;
                    RTLIL::IdString eid = uid(RTLIL::escape_id(wname));
                    RTLIL::Wire* ewire = module->wire(eid);
                    if (!ewire) {
                        ewire = module->addWire(eid, ew);
                        add_src_attribute(ewire->attributes, an);
                        if (flat)
                            module->connect(RTLIL::SigSpec(ewire),
                                            RTLIL::SigSpec(flat).extract(i * ew, ew));
                    }
                    name_map[ename] = ewire;
                    if (!gs_path.empty()) name_map[wname] = ewire;
                }
            } else {
                log_warning("UHDM: Gen-scope array_net '%s' with unresolved "
                            "dims (n=%d, w=%d) — skipped\n",
                            an_name.c_str(), asize, ew);
            }
        }
    }

    // Import variables declared in the generate scope
    if (uhdm_scope->Variables()) {
        uhdm_trace("UHDM: Found %d variables in generate scope\n", (int)uhdm_scope->Variables()->size());
        for (auto var : *uhdm_scope->Variables()) {
            // Variables can be logic_var or other types, we need to handle them
            // For now, create a wire for each variable
            std::string var_name = std::string(var->VpiName());

            // Generate-scope array variable that is a memory — e.g. a register
            // file `logic [XLEN-1:0] gpr [0:2**AW-1]` inside a generate `else`
            // branch (rp32 r5p_gpr_1r1w).  The module-level path creates an
            // RTLIL memory via create_memory_from_array; the gen-scope path must
            // too, otherwise the whole array collapses to a 1-bit wire and every
            // read returns ~0.  Registered under the bare name so the always_ff
            // memory-write scan and the bit-select read (which use the bare
            // signal name) resolve to it.
            if (var->UhdmType() == uhdmarray_var) {
                if (auto av = any_cast<const UHDM::array_var*>(var)) {
                    // WHOLE-array-accessed or MULTI-dim struct array declared
                    // inside a generate scope (CVA6 bht/btb ASIC tables
                    // `bht_d[NR_ROWS-1:0][IPF-1:0]` with `bht_d = bht_q`):
                    // flat canonical wire + per-row aliases, bare name (the
                    // accesses inside the scope use the bare name).
                    bool whole = whole_array_accessed_names.count(var_name) > 0;
                    bool multi = av->Ranges() && av->Ranges()->size() > 1;
                    // NOTE: not gated on is_memory_array — it doesn't
                    // recognize anonymous-STRUCT elements (btb_d/btb_q).
                    if ((whole || multi) &&
                        av->Variables() && !av->Variables()->empty()) {
                        if (materialize_flat_struct_array(
                                var_name, av->Ranges(),
                                av->Variables()->at(0), av))
                            continue;
                    }
                    // STRUCT/complex-element array_var that none of the
                    // branches below claim (ibex_cs_registers'
                    // `pmp_cfg_t pmp_cfg [PMPNumRegions]`, written by
                    // per-region INSTANCE outputs): the generic
                    // fallthrough made ONE 1-bit wire and every element
                    // reference dangled (the per-region CSR outputs
                    // imported as constant X).  Materialize per-element
                    // wires like the array_net path above.
                    {
                        const UHDM::any* inner =
                            (av->Variables() && !av->Variables()->empty())
                                ? (*av->Variables())[0] : nullptr;
                        bool inner_struct = inner &&
                            inner->UhdmType() == uhdmstruct_var;
                        bool whole2 = whole_array_accessed_names.count(var_name) > 0;
                        bool multi2 = av->Ranges() && av->Ranges()->size() > 1;
                        bool inst_written2 =
                            inst_elem_written_arrays.count(var_name) > 0;
                        // Also SCALAR-element arrays (`logic stall [Share]` in
                        // acc_alu_bignum's gen_pqc_wsr): not a memory, so no
                        // branch below claimed them and the whole array became
                        // ONE 1-bit wire — `stall[1]` read garbage and the
                        // share-1 KMAC message register never took a write.
                        bool scalar_elems = inner && !inner_struct &&
                            !is_memory_array(av);
                        if ((inner_struct || inst_written2 || scalar_elems) && !whole2 && !multi2 &&
                            (inst_written2 || !is_memory_array(av)) &&
                            !async_reset_filled_arrays.count(var_name)) {
                            int asize = 0, alow = 0, ew = 0;
                            if (av->Ranges() && !av->Ranges()->empty()) {
                                auto r0 = (*av->Ranges())[0];
                                RTLIL::SigSpec l = import_expression(
                                    any_cast<const expr*>(r0->Left_expr()));
                                RTLIL::SigSpec r = import_expression(
                                    any_cast<const expr*>(r0->Right_expr()));
                                if (l.is_fully_const() && r.is_fully_const()) {
                                    int lv = l.as_const().as_int();
                                    int rv = r.as_const().as_int();
                                    asize = std::abs(lv - rv) + 1;
                                    alow = std::min(lv, rv);
                                }
                            }
                            if (inner) ew = get_width(inner, current_instance);
                            if (asize > 0 && ew > 0) {
                                uhdm_trace("UHDM: Gen-scope struct array_var '%s' — "
                                    "per-element wires (n=%d, w=%d)\n",
                                    var_name.c_str(), asize, ew);
                                std::string gs_path = get_current_gen_scope();
                                for (int i = 0; i < asize; i++) {
                                    std::string ename = var_name + "[" +
                                        std::to_string(alow + i) + "]";
                                    // scope-qualified id (see the cont_assign branch below)
                                    std::string wname = gs_path.empty() ? ename : gs_path + "." + ename;
                                    RTLIL::IdString eid = uid(RTLIL::escape_id(wname));
                                    RTLIL::Wire* ewire = module->wire(eid);
                                    if (!ewire) {
                                        ewire = module->addWire(eid, ew);
                                        add_src_attribute(ewire->attributes, av);
                                    }
                                    {
                                        name_map[ename] = ewire;
                                        if (!gs_path.empty())
                                            name_map[gs_path + "." + ename] = ewire;
                                    }
                                }
                                continue;
                            }
                        }
                    }
                    // WHOLE-array use inside THIS generate scope — a whole
                    // assignment-pattern assign and/or the array passed as an
                    // unpacked-array port actual (OpenTitan acc_alu_bignum's
                    // `g_flag_groups[i]`: `flags_t flags_d_mux_in [NFlagsSrcs];
                    // assign flags_d_mux_in = '{...}; prim_onehot_mux ...
                    // .in_i(flags_d_mux_in)`).  The module-level whole-access
                    // scan never sees gen-scope assigns/instances, so the
                    // array became a bare-named $memory, the pattern assign and
                    // the port connection found no wire and auto-created 1-bit
                    // wires (or collided across iterations).  Build a
                    // SCOPE-qualified flat wire (elem0@LSB) plus scoped element
                    // aliases, like the module-level whole-accessed array.
                    {
                        // EXACT ref_obj only: bit_select / part_select derive
                        // from ref_obj, and an element access (`mem[a]`) is
                        // not a whole-array use (gpr_genscope_repro).
                        auto ref_named = [&](const UHDM::any* a) -> bool {
                            if (!a || a->UhdmType() != uhdmref_obj) return false;
                            return std::string(any_cast<const UHDM::ref_obj*>(a)->VpiName()) == var_name;
                        };
                        bool scope_whole = false;
                        if (uhdm_scope->Cont_assigns())
                            for (auto ca : *uhdm_scope->Cont_assigns())
                                if (ref_named(ca->Lhs()) || ref_named(ca->Rhs())) {
                                    scope_whole = true;
                                    break;
                                }
                        if (!scope_whole && gen_scope_whole_in_proc.count(var_name))
                            scope_whole = true;
                        if (!scope_whole && uhdm_scope->Modules())
                            for (auto mi2 : *uhdm_scope->Modules()) {
                                if (!mi2->Ports()) continue;
                                for (auto pt : *mi2->Ports())
                                    if (ref_named(pt->High_conn())) { scope_whole = true; break; }
                                if (scope_whole) break;
                            }
                        const UHDM::any* inner3 =
                            (av->Variables() && !av->Variables()->empty())
                                ? (*av->Variables())[0] : nullptr;
                        bool one_dim = av->Ranges() && av->Ranges()->size() == 1;
                        if (scope_whole && one_dim && inner3 &&
                            !async_reset_filled_arrays.count(var_name)) {
                            int asize = 0, alow = 0;
                            auto r0 = (*av->Ranges())[0];
                            RTLIL::SigSpec l = import_expression(
                                any_cast<const expr*>(r0->Left_expr()));
                            RTLIL::SigSpec r = import_expression(
                                any_cast<const expr*>(r0->Right_expr()));
                            if (l.is_fully_const() && r.is_fully_const()) {
                                int lv = l.as_const().as_int();
                                int rv = r.as_const().as_int();
                                asize = std::abs(lv - rv) + 1;
                                alow = std::min(lv, rv);
                            }
                            int ew = get_width(inner3, current_instance);
                            if (asize > 0 && ew > 0) {
                                std::string gs3 = get_current_gen_scope();
                                std::string fname = gs3.empty() ? var_name : gs3 + "." + var_name;
                                RTLIL::IdString fid = uid(RTLIL::escape_id(fname));
                                RTLIL::Wire* flat = module->wire(fid);
                                if (!flat) {
                                    flat = module->addWire(fid, asize * ew);
                                    add_src_attribute(flat->attributes, av);
                                }
                                name_map[var_name] = flat;
                                if (!gs3.empty()) name_map[fname] = flat;
                                for (int i = 0; i < asize; i++) {
                                    std::string ename = var_name + "[" + std::to_string(alow + i) + "]";
                                    std::string wname = gs3.empty() ? ename : gs3 + "." + ename;
                                    RTLIL::IdString eid = uid(RTLIL::escape_id(wname));
                                    RTLIL::Wire* ewire = module->wire(eid);
                                    if (!ewire) {
                                        ewire = module->addWire(eid, ew);
                                        add_src_attribute(ewire->attributes, av);
                                        module->connect(RTLIL::SigSpec(ewire),
                                                        RTLIL::SigSpec(flat).extract(i * ew, ew));
                                    }
                                    name_map[ename] = ewire;
                                    if (!gs3.empty()) name_map[wname] = ewire;
                                }
                                uhdm_trace("UHDM: Gen-scope array_var '%s' used whole in its scope — "
                                    "flat %s (n=%d, w=%d) + element aliases\n",
                                    var_name.c_str(), fname.c_str(), asize, ew);
                                continue;
                            }
                        }
                    }
                    if (is_memory_array(av)) {
                        // Element-written by cont_assigns, or comb-only
                        // (accessed only from combinational always blocks):
                        // per-element wires under the BARE element names
                        // (accesses inside the scope use bare names),
                        // mirroring the module-level branches.  A $memory is
                        // wrong for both: cont_assign writes have no process
                        // to carry a $memwr, and comb read-after-write
                        // in-block semantics need element wires (ibex_alu
                        // bitcnt_partial's Brent-Kung tree).
                        // Cleared by an async reset (a $memory cannot carry
                        // it): per-element registers, like the module-level
                        // path (acc_alu_bignum gen_pqc_wsr's per-share regs).
                        if (cont_elem_written.count(var_name) ||
                            async_reset_filled_arrays.count(var_name) ||
                            comb_only_arrays.count(var_name) ||
                            scope_inst_elem_written.count(var_name) ||
                            inst_elem_written_arrays.count(var_name)) {
                            // Also the INSTANCE-output-written case: an array
                            // declared in a gen scope (`gen_trigger_regs`'
                            // tmatch_value_q [DbgHwBreakNum]) whose elements
                            // are per-index ibex_csr `.rd_data_o` outputs and
                            // read dynamically (`tmatch_value_q[tselect_q]`) —
                            // an instance output cannot drive a $memory, so it
                            // became one with no writers and every read
                            // returned 0.
                            int asize = 0, alow = 0, ew = 0;
                            if (av->Ranges() && !av->Ranges()->empty()) {
                                auto r0 = (*av->Ranges())[0];
                                RTLIL::SigSpec l = import_expression(
                                    any_cast<const expr*>(r0->Left_expr()));
                                RTLIL::SigSpec r = import_expression(
                                    any_cast<const expr*>(r0->Right_expr()));
                                if (l.is_fully_const() && r.is_fully_const()) {
                                    int lv = l.as_const().as_int();
                                    int rv = r.as_const().as_int();
                                    asize = std::abs(lv - rv) + 1;
                                    alow = std::min(lv, rv);
                                }
                            }
                            if (av->Variables() && !av->Variables()->empty())
                                ew = get_width(av->Variables()->at(0), current_instance);
                            if (asize > 0 && ew > 0) {
                                uhdm_trace("UHDM: Gen-scope array_var '%s' element-written by "
                                    "cont_assigns — per-element wires (n=%d, w=%d)\n",
                                    var_name.c_str(), asize, ew);
                                // Wire ids are SCOPE-QUALIFIED: a generate FOR
                                // loop (keccak_2share's `g_chi_w[x]` with
                                // `sheet_t sheet0[Share]` in every iteration)
                                // otherwise collapses all iterations onto one
                                // `\sheet0[k]` wire — every iteration's assign
                                // drove it (320 conflicting drivers).  The bare
                                // name_map alias tracks the CURRENT iteration
                                // (its own assigns/processes are imported next).
                                std::string gs_path2 = get_current_gen_scope();
                                for (int i = 0; i < asize; i++) {
                                    std::string ename = var_name + "[" +
                                        std::to_string(alow + i) + "]";
                                    std::string wname = gs_path2.empty() ? ename : gs_path2 + "." + ename;
                                    RTLIL::IdString eid = uid(RTLIL::escape_id(wname));
                                    RTLIL::Wire* ewire = module->wire(eid);
                                    if (!ewire) {
                                        ewire = module->addWire(eid, ew);
                                        add_src_attribute(ewire->attributes, av);
                                    }
                                    name_map[ename] = ewire;
                                    if (!gs_path2.empty()) name_map[wname] = ewire;
                                }
                                continue;
                            }
                        }
                        {
                            // Qualify a BLOCK-LOCAL memory with its generate
                            // scope, exactly as the array_net path above
                            // does.  Without it every instance of
                            // `for (genvar i) begin : gen_rf logic [..]
                            // rf_local [N]; ... end` created ONE memory named
                            // `rf_local`, so the instances SHARED storage --
                            // read_verilog makes `gen_rf[0].rf_local` and
                            // `gen_rf[1].rf_local` -- and the second
                            // instance's $meminit cell collided with the
                            // first, aborting the read with
                            // `Assert count_id(cell->name) == 0 failed`
                            // (OpenTitan otbn_rf_bignum_fpga, a read-fail
                            // row).  resolve_mem_id() maps the bare select
                            // names back to the scoped memory.
                            std::string gsp = get_current_gen_scope();
                            std::string mem_name =
                                gsp.empty() ? std::string(av->VpiName())
                                            : gsp + "." + std::string(av->VpiName());
                            create_memory_from_array(av, mem_name);
                        }
                        continue;
                    }
                    // PURE unpacked array (1-bit / no packed dimension), so
                    // is_memory_array() does not claim it: `logic v_q [Share]`
                    // written one element per always_ff.  The module-level
                    // importer materialises `\v_q[0]`, `\v_q[1]` for exactly
                    // this shape ("1D unpacked with bit-select-only access");
                    // the gen-scope path had no such branch, so the array fell
                    // through to the generic single-wire creation below and
                    // came out as ONE 1-bit reg — element [1] aliased onto [0]
                    // and every read of it was X (pavona acc_alu_bignum
                    // gen_pqc_wsr.kmac_msg_valid_q: read_slang keeps 2 bits,
                    // read_uhdm kept 1).  Wire ids are scope-qualified with a
                    // bare-name alias, like the element branch above.
                    if (av->Ranges() && av->Ranges()->size() == 1 &&
                        !whole_array_accessed_names.count(var_name)) {
                        auto r0 = (*av->Ranges())[0];
                        int asize = 0, alow = 0, ew = 1;
                        if (r0->Left_expr() && r0->Right_expr()) {
                            RTLIL::SigSpec l = import_expression(
                                any_cast<const expr*>(r0->Left_expr()));
                            RTLIL::SigSpec r = import_expression(
                                any_cast<const expr*>(r0->Right_expr()));
                            if (l.is_fully_const() && r.is_fully_const()) {
                                int lv = l.as_const().as_int();
                                int rv = r.as_const().as_int();
                                asize = std::abs(lv - rv) + 1;
                                alow = std::min(lv, rv);
                            }
                        }
                        if (av->Variables() && !av->Variables()->empty())
                            ew = get_width(av->Variables()->at(0), current_instance);
                        if (asize > 0 && ew > 0) {
                            uhdm_trace("UHDM: Gen-scope array_var '%s' pure 1-D unpacked — "
                                "per-element wires (n=%d, w=%d)\n",
                                var_name.c_str(), asize, ew);
                            std::string gs_path3 = get_current_gen_scope();
                            for (int i = 0; i < asize; i++) {
                                std::string ename = var_name + "[" +
                                    std::to_string(alow + i) + "]";
                                std::string wname = gs_path3.empty()
                                                        ? ename : gs_path3 + "." + ename;
                                RTLIL::IdString eid = uid(RTLIL::escape_id(wname));
                                RTLIL::Wire* ewire = module->wire(eid);
                                if (!ewire) {
                                    ewire = module->addWire(eid, ew);
                                    add_src_attribute(ewire->attributes, av);
                                }
                                name_map[ename] = ewire;
                                if (!gs_path3.empty()) name_map[wname] = ewire;
                            }
                            continue;
                        }
                    }
                }
            }
            std::string full_gen_path = get_current_gen_scope();
            std::string hierarchical_name = full_gen_path + "." + var_name;
            int width = get_width(var, current_instance);

            // A gen-scope packed array whose element type is a TYPE PARAMETER
            // (`DataType [2**NumLevels-2:0] data_nodes` in rr_arb_tree's
            // gen_arbiter): the elaborated logic_var carries the outer Range
            // but NO typespec at all, so get_width defaulted to 1 and the
            // whole arbiter data path collapsed (fpnew_top's status/valid
            // outputs stuck at 0 — ex_stage / fpu_wrap).  The element type's
            // NAME survives in the DEF module's Typespecs() as a named
            // typespec on the same declaration line; resolve that name
            // against THIS instance's bound type parameters.
            int tp_elem_w = 0, tp_outer_l = -1, tp_outer_r = -1;
            if (width <= 1) {
                const UHDM::VectorOfrange* vrgs = nullptr;
                const UHDM::any* vts = nullptr;
                if (auto lv = dynamic_cast<const UHDM::logic_var*>(var)) {
                    vrgs = lv->Ranges();
                    if (lv->Typespec()) vts = lv->Typespec()->Actual_typespec();
                }
                auto mi = dynamic_cast<const UHDM::module_inst*>(current_instance);
                if (vrgs && !vrgs->empty() && !vts && mi &&
                    uhdm_design && uhdm_design->AllModules()) {
                    const UHDM::module_inst* def = nullptr;
                    std::string dn = std::string(mi->VpiDefName());
                    for (auto m : *uhdm_design->AllModules())
                        if (std::string(m->VpiDefName()) == dn) { def = m; break; }
                    // The element type NAME survives only on def-side
                    // references to the same variable (a ref_var whose
                    // typespec is the named/unsupported typespec of the
                    // declaration).  Scan the def module for one.
                    struct TypeNameFinder : public UHDM::UhdmListener {
                        std::string target;
                        std::string found;
                        void enterRef_var(const UHDM::ref_var* const o) override {
                            if (!found.empty()) return;
                            if (std::string(o->VpiName()) != target) return;
                            if (o->Typespec() && o->Typespec()->Actual_typespec()) {
                                std::string tn(
                                    o->Typespec()->Actual_typespec()->VpiName());
                                if (!tn.empty()) found = tn;
                            }
                        }
                    };
                    std::string tname;
                    if (def) {
                        TypeNameFinder tf;
                        tf.target = var_name;
                        confine_listener_to_def(tf, uhdm_design, def);
                        tf.listenAny(def);
                        tname = tf.found;
                    }
                    if (!tname.empty() && mi->Parameters()) {
                        for (auto ip : *mi->Parameters()) {
                            if (ip->UhdmType() != uhdmtype_parameter) continue;
                            if (std::string(ip->VpiName()) != tname) continue;
                            auto itp = any_cast<const UHDM::type_parameter*>(ip);
                            if (itp->Typespec() && itp->Typespec()->Actual_typespec())
                                tp_elem_w = get_width_from_typespec(
                                    itp->Typespec()->Actual_typespec(),
                                    current_instance);
                            break;
                        }
                    }
                    if (tp_elem_w > 0) {
                        auto r0 = (*vrgs)[0];
                        RTLIL::SigSpec l = import_expression(r0->Left_expr());
                        RTLIL::SigSpec r = import_expression(r0->Right_expr());
                        if (l.is_fully_const() && r.is_fully_const()) {
                            tp_outer_l = l.as_const().as_int();
                            tp_outer_r = r.as_const().as_int();
                            int n = std::abs(tp_outer_l - tp_outer_r) + 1;
                            width = n * tp_elem_w;
                            uhdm_trace("UHDM: gen-scope var '%s' element type '%s' "
                                "resolved via type parameter: %d x %d = %d bits\n",
                                var_name.c_str(), tname.c_str(), n, tp_elem_w,
                                width);
                        } else {
                            tp_elem_w = 0;
                        }
                    }
                }
            }

            // The wire may already exist if it was referenced (created on demand)
            // by an outer process before we got here.  In that case we still
            // need to drive its initializer expression — otherwise the wire
            // stays at X.  Look up the existing wire instead of skipping.
            RTLIL::Wire* w = nullptr;
            if (name_map.count(hierarchical_name)) {
                w = name_map[hierarchical_name];
            } else {
                w = create_wire(hierarchical_name, width);
                wire_map[var] = w;
                // Don't map simple name to avoid conflicts between generate instances
                name_map[hierarchical_name] = w;  // Map the full hierarchical name
                // Set signedness for signed variables (e.g., integer)
                if (var->VpiSigned()) {
                    w->is_signed = true;
                }
                uhdm_trace("UHDM: Created wire '%s' (width=%d, signed=%d) for generate scope variable\n",
                    hierarchical_name.c_str(), width, w->is_signed ? 1 : 0);
            }
            // Element geometry for the type-param packed array: bit_select
            // and var_select reads/writes element-index through these attrs.
            // A gen-scope packed array whose element type is a local TYPEDEF
            // (`mshr_sram_wbyteenable_t [WAYS-1:0] mshr_wbyteenable` in
            // hpdcache_mshr) sizes correctly as a whole, so the type-param
            // recovery above (which only runs when get_width failed) never
            // stamps the element geometry — and `wbe[i] = '1` then wrote a
            // SINGLE BIT per way instead of a whole byte-enable, leaving all
            // but the low byte of each MSHR RAM word unwritten (X).  Derive
            // the element width from the declared outer range whenever the
            // variable is a packed array with a wider-than-1-bit element.
            if (w && tp_elem_w <= 1) {
                const UHDM::VectorOfrange* vr = nullptr;
                if (auto lv2 = dynamic_cast<const UHDM::logic_var*>(var))
                    vr = lv2->Ranges();
                else if (auto pv2 = dynamic_cast<const UHDM::packed_array_var*>(var))
                    vr = pv2->Ranges();
                // A plain multi-range declaration
                // (`logic [NUM_OPERANDS-1:0][LANE_WIDTH-1:0] local_operands`)
                // carries NO ranges on the variable: they live on its
                // logic_typespec.  Without the geometry an element-RANGE
                // select used as a child port actual,
                // `.operands_i(local_operands[1:0])` in fpnew's multi-format
                // slice, was imported as a 2-BIT slice and the lane's divider
                // / sqrt unit saw garbage operands (core-v-mcu fpnew_top).
                if ((!vr || vr->empty()) && var) {
                    const UHDM::ref_typespec* rt = nullptr;
                    if (auto lv3 = dynamic_cast<const UHDM::logic_var*>(var)) rt = lv3->Typespec();
                    else if (auto pv3 = dynamic_cast<const UHDM::packed_array_var*>(var)) rt = pv3->Typespec();
                    if (rt && rt->Actual_typespec() &&
                        rt->Actual_typespec()->UhdmType() == uhdmlogic_typespec) {
                        auto lts = any_cast<const UHDM::logic_typespec*>(rt->Actual_typespec());
                        if (lts->Ranges() && lts->Ranges()->size() >= 2) vr = lts->Ranges();
                    }
                }
                if (vr && !vr->empty() && width > 1) {
                    auto r0 = (*vr)[0];
                    RTLIL::SigSpec l = import_expression(r0->Left_expr());
                    RTLIL::SigSpec r = import_expression(r0->Right_expr());
                    if (l.is_fully_const() && r.is_fully_const()) {
                        int ol = l.as_const().as_int();
                        int orr = r.as_const().as_int();
                        int osz = std::abs(ol - orr) + 1;
                        if (osz > 1 && (width % osz) == 0 &&
                            (width / osz) > 1) {
                            tp_elem_w = width / osz;
                            tp_outer_l = ol;
                            tp_outer_r = orr;
                            uhdm_trace("UHDM: gen-scope packed array '%s': outer "
                                "[%d:%d] elem_w=%d (from declared range)\n",
                                var_name.c_str(), ol, orr, tp_elem_w);
                        }
                    }
                }
            }
            if (w && tp_elem_w > 1 && tp_outer_l >= 0 && tp_outer_r >= 0 &&
                !w->attributes.count(uid(RTLIL::escape_id("packed_elem_width")))) {
                w->attributes[uid(RTLIL::escape_id("packed_elem_width"))] =
                    RTLIL::Const(tp_elem_w);
                w->attributes[uid(RTLIL::escape_id("packed_outer_left"))] =
                    RTLIL::Const(tp_outer_l);
                w->attributes[uid(RTLIL::escape_id("packed_outer_right"))] =
                    RTLIL::Const(tp_outer_r);
            }
            if (w) {
                // If the variable has an initializer expression, create a continuous
                // assignment to drive the wire with its initial value.
                // e.g. "integer x = -1;" → "assign \gen.x = 32'hFFFFFFFF;"
                const UHDM::expr* init_expr = var->Expr();
                if (init_expr) {
                    RTLIL::SigSpec init_val = import_expression(init_expr);
                    if (!init_val.empty()) {
                        if (init_val.size() < w->width) {
                            // Determine source signedness to choose between sign- and zero-extension
                            bool src_signed = false;
                            if (init_val.is_wire() && init_val.as_wire()->is_signed) {
                                src_signed = true;
                            } else {
                                // Check the UHDM init expression for signedness.
                                // For ref_obj: VpiSigned() on `variables` may be false even
                                // when the source is `reg signed` — Surelog records the
                                // signedness only on the typespec.  Walk to the typespec.
                                if (init_expr->UhdmType() == uhdmref_obj) {
                                    auto ref = any_cast<const UHDM::ref_obj*>(init_expr);
                                    if (ref && ref->Actual_group()) {
                                        auto* tgt_var = dynamic_cast<const UHDM::variables*>(ref->Actual_group());
                                        auto* tgt_par = dynamic_cast<const UHDM::parameter*>(ref->Actual_group());
                                        // `reg signed` lands as a logic_net (not variables) in
                                        // the elaborated model — handle it explicitly.
                                        auto* tgt_net = dynamic_cast<const UHDM::net*>(ref->Actual_group());
                                        if (tgt_var) {
                                            if (tgt_var->VpiSigned()) src_signed = true;
                                            else if (tgt_var->Typespec() && tgt_var->Typespec()->Actual_typespec())
                                                src_signed = is_typespec_signed(tgt_var->Typespec()->Actual_typespec());
                                        }
                                        if (!src_signed && tgt_par) {
                                            if (tgt_par->VpiSigned()) src_signed = true;
                                            else if (tgt_par->Typespec() && tgt_par->Typespec()->Actual_typespec())
                                                src_signed = is_typespec_signed(tgt_par->Typespec()->Actual_typespec());
                                        }
                                        if (!src_signed && tgt_net) {
                                            if (tgt_net->VpiSigned()) src_signed = true;
                                            else if (tgt_net->Typespec() && tgt_net->Typespec()->Actual_typespec())
                                                src_signed = is_typespec_signed(tgt_net->Typespec()->Actual_typespec());
                                        }
                                    }
                                } else if (init_expr->UhdmType() == uhdmfunc_call) {
                                    // Function return signedness: walk Function -> Return -> Typespec.
                                    auto fc = any_cast<const UHDM::func_call*>(init_expr);
                                    if (fc && fc->Function()) {
                                        if (fc->Function()->VpiSigned())
                                            src_signed = true;
                                        else if (auto ret = fc->Function()->Return()) {
                                            if (ret->VpiSigned()) src_signed = true;
                                            else if (ret->Typespec() && ret->Typespec()->Actual_typespec())
                                                src_signed = is_typespec_signed(ret->Typespec()->Actual_typespec());
                                        }
                                    }
                                }
                            }
                            init_val.extend_u0(w->width, src_signed || w->is_signed);
                        } else if (init_val.size() > w->width) {
                            init_val = init_val.extract(0, w->width);
                        }
                        // A process in this generate scope drives the variable
                        // (`logic internal_reset = 1'b1; always_ff ... <= 1'b0;`,
                        // hdl-util/hdmi serializer): the initializer is the
                        // register's power-up value, an `\init` attribute, as the
                        // net-declaration path above already does.  A `connect`
                        // made the constant a second driver that `opt` kept over
                        // the flop -- the serializer's reset never released and
                        // 246 of 302 co-sim cycles diverged.
                        std::string bare = var_name;
                        if (auto d = bare.rfind('.'); d != std::string::npos) bare = bare.substr(d + 1);
                        if (init_val.is_fully_const() && gen_scope_proc_written.count(bare)) {
                            w->attributes[ID::init] = init_val.as_const();
                            uhdm_trace("UHDM: Set \\init on gen-scope reg '%s' (a process drives it) [wire %s, module %s]\n",
                                hierarchical_name.c_str(), w->name.str().c_str(), module->name.str().c_str());
                        } else {
                            module->connect(RTLIL::SigSpec(w), init_val);
                            uhdm_trace("UHDM: Added initializer assignment for '%s'\n", hierarchical_name.c_str());
                        }
                    }
                }
            }
        }
    }
    
    // Import module instances within the generate scope
    if (uhdm_scope->Modules()) {
        uhdm_trace("UHDM: Found %d module instances in generate scope '%s'\n", 
            (int)uhdm_scope->Modules()->size(), scope_name.c_str());
        
        for (auto mod_inst : *uhdm_scope->Modules()) {
            // Just import the module instance
            // The module definition should already exist from the top-level import
            uhdm_trace("UHDM: Importing module instance '%s' of type '%s' in generate scope\n",
                std::string(mod_inst->VpiName()).c_str(), std::string(mod_inst->VpiDefName()).c_str());
            import_instance(mod_inst);
            // import_instance -> import_module imports the instance's OWN body but
            // NOT its child instantiations (that recursion lives only in
            // import_module_hierarchy).  For a generate-scope-nested parameterized
            // module that left the paramod body EMPTY — e.g. degu SoC's
            // gen_gpio.gpio (tcb_lite_dev_gpio paramod) never instantiated its
            // tcb_dev_gpio child, so gpio_o was undriven.  Recurse into the
            // elaborated instance's children so their cells are created in the
            // paramod body — but ONLY for children whose cell is actually MISSING,
            // so submodules already imported through the normal path aren't
            // double-instantiated (which produced duplicate cells -> cosim
            // mismatch on the *InGenScope* / *PassedToSubmodule* tests).
            if (mod_inst->Modules()) {
                RTLIL::Module* inst_mod = nullptr;
                auto mn = inst_to_modname_.find(mod_inst);
                if (mn != inst_to_modname_.end())
                    inst_mod = design->module(RTLIL::escape_id(mn->second));
                for (auto child : *mod_inst->Modules()) {
                    if (inst_mod && inst_mod->cell(
                            RTLIL::escape_id(std::string(child->VpiName()))))
                        continue;  // already instantiated
                    import_module_hierarchy(child, true);
                }
            }
        }
    }
    
    // Import processes (always blocks) within the generate scope
    if (uhdm_scope->Process()) {
        uhdm_trace("UHDM: Found %d processes in generate scope\n", (int)uhdm_scope->Process()->size());
        for (auto process : *uhdm_scope->Process()) {
            try {
                ProcessBudgetScope process_budget(this);
                import_process(process);
            } catch (const std::exception& e) {
                log_error("UHDM: Exception in process import within generate scope: %s\n", e.what());
            }
        }
    }
    
    // Recursively import nested generate scopes BEFORE continuous assignments
    // This ensures all wires in nested scopes are created before assignments reference them
    if (uhdm_scope->Gen_scope_arrays()) {
        uhdm_trace("UHDM: Found nested generate scope arrays\n");
        for (auto nested_array : *uhdm_scope->Gen_scope_arrays()) {
            if (nested_array->Gen_scopes()) {
                for (auto nested_scope : *nested_array->Gen_scopes()) {
                    // The nested scope will push its name onto the stack
                    import_gen_scope(nested_scope);
                }
            }
        }
    }
    
    // Import continuous assignments within the generate scope
    // Do this AFTER nested generate scopes so all wires are available
    if (uhdm_scope->Cont_assigns()) {
        uhdm_trace("UHDM: Found %d continuous assignments in generate scope\n", (int)uhdm_scope->Cont_assigns()->size());
        for (auto cont_assign : *uhdm_scope->Cont_assigns()) {
            try {
                import_continuous_assign(cont_assign);
            } catch (const std::exception& e) {
                log_error("UHDM: Exception in continuous assignment import within generate scope: %s\n", e.what());
            }
        }
    }
    
    // Pop this scope from the stack before returning
    gen_scope_proc_written.swap(saved_gen_written);
    gen_scope_stack.pop_back();
    uhdm_trace("UHDM: Popped scope '%s', stack depth: %zu\n", 
        scope_name.c_str(), gen_scope_stack.size());
    current_scope = nullptr;
}


// An instance of a module declared `(* blackbox *)` in the SOURCE keeps the
// base type, with its overrides as CELL parameters, as read_verilog and
// read_slang do (`LUT1 #(.INIT(2'h1)) u (...)`).  A
// `$paramod\LUT1\INIT=s32'...` type names a module that exists only inside
// this design: write_verilog then instantiates a module no other tool has,
// and the vendor primitive the stub stands for (wireguard-fpga's Xilinx
// LUT1 / BUFG / ODDR stubs in bb.sv) cannot be bound to a model -- the
// SoC's co-sim netlist did not build.  The blackbox attribute is set at this
// point only from the source: the body-less detection runs after the
// hierarchy walk.
void UhdmImporter::retype_source_blackbox_cell(RTLIL::Cell* cell,
                                               const module_inst* inst,
                                               std::string base_name)
{
    if (!cell || !inst) return;
    if (base_name.rfind("work@", 0) == 0) base_name = base_name.substr(5);
    // An UNDEFINED module instantiated with overrides is a
    // `$paramod\parent::name\P=...` stub with 1-bit ports, and `hierarchy`
    // then cut every connection to bit 0 (caliptra-ss: three 32-bit
    // `ahb_hrdata` buses driven by a missing usb2 hub module, [31:1]
    // undriven).  Keep the overrides for the stub resolution in
    // import_design, which retypes the cell to the bare black box.
    if (allow_undefined_modules && base_name.find("::") != std::string::npos &&
        cell->type.str().rfind("$paramod", 0) == 0) {
        undefined_paramod_cell_params_[cell] = override_cell_params(inst);
        return;
    }
    RTLIL::IdString base_id = uid(RTLIL::escape_id(base_name));
    if (cell->type == base_id) return;
    RTLIL::Module* base_mod = design->module(base_id);
    RTLIL::Module* inst_mod = design->module(cell->type);
    if (!base_mod) {
        // A black box whose definition was never imported under its own
        // name (PLLE2_BASE: string-valued defaults, see
        // string_default_never_elaborated): the interface is the
        // specialisation's, which a black box shares with its base.
        if (!inst_mod || !inst_mod->get_bool_attribute(ID::blackbox)) return;
        base_mod = design->addModule(base_id);
        base_mod->attributes = inst_mod->attributes;
        for (auto w : inst_mod->wires()) {
            if (!w->port_id) continue;
            RTLIL::Wire* nw = base_mod->addWire(w->name, w->width);
            nw->port_id = w->port_id;
            nw->port_input = w->port_input;
            nw->port_output = w->port_output;
            nw->start_offset = w->start_offset;
            nw->upto = w->upto;
            nw->is_signed = w->is_signed;
            nw->attributes = w->attributes;
        }
        base_mod->avail_parameters = inst_mod->avail_parameters;
        base_mod->parameter_default_values = inst_mod->parameter_default_values;
        base_mod->fixup_ports();
    }
    if (!base_mod->get_bool_attribute(ID::blackbox) &&
        !(inst_mod && inst_mod->get_bool_attribute(ID::blackbox)))
        return;
    cell->type = base_id;
    for (auto& kv : override_cell_params(inst)) cell->setParam(kv.first, kv.second);
}

// The parameter OVERRIDES of an instance, valued and sized the way
// read_verilog writes them on a black-box cell.
dict<RTLIL::IdString, RTLIL::Const> UhdmImporter::override_cell_params(const module_inst* inst)
{
    dict<RTLIL::IdString, RTLIL::Const> params;
    if (!inst || !inst->Param_assigns()) return params;
    for (auto pa : *inst->Param_assigns()) {
        auto lhs = pa->Lhs();
        if (!lhs || !pa->Rhs()) continue;
        // Only the overrides, as read_verilog writes them: the elaborated
        // instance lists every parameter, defaults included.
        if (!pa->VpiOverriden()) continue;
        auto lp = dynamic_cast<const parameter*>(lhs);
        if (lp && lp->VpiLocalParam()) continue;
        auto rhs = dynamic_cast<const expr*>(pa->Rhs());
        if (!rhs) continue;
        RTLIL::SigSpec v = import_expression(rhs);
        if (v.empty() || !v.is_fully_const()) continue;
        RTLIL::Const pc = v.as_const();
        if (auto c = dynamic_cast<const constant*>(rhs))
            if (std::string(c->VpiValue()).rfind("STRING:", 0) == 0) {
                params[uid(RTLIL::escape_id(std::string(lhs->VpiName())))] =
                    RTLIL::Const(std::string(c->VpiValue()).substr(7));
                continue;
            }
        // Sized like the override (`.INIT(2'b01)` -> 2'h1), as read_verilog
        // does for a parameter declared `[1:0]`.  Surelog gives that
        // parameter an int typespec, so the constant's own size is the
        // reliable width.
        int w = 0;
        bool unsized_int = false;
        if (auto c = dynamic_cast<const constant*>(rhs)) {
            if (c->VpiSize() > 0) w = c->VpiSize();
            // An unsized decimal literal (`.P(3)`) is a 32-bit signed
            // integer, which is how read_verilog writes it; Surelog sizes
            // it 64.
            std::string_view dc = c->VpiDecompile();
            int ct = c->VpiConstType();
            if (!dc.empty() && dc.find('\'') == std::string_view::npos &&
                (ct == vpiDecConst || ct == vpiIntConst || ct == vpiUIntConst)) {
                w = 32;
                unsized_int = true;
            }
        }
        {
            if (w > 0 && w != (int)pc.size()) {
                RTLIL::SigSpec ps(pc);
                ps.extend_u0(w, (pc.flags & RTLIL::CONST_FLAG_SIGNED) != 0);
                pc = ps.as_const();
            }
            if (unsized_int) pc.flags |= RTLIL::CONST_FLAG_SIGNED;
        }
        params[uid(RTLIL::escape_id(std::string(lhs->VpiName())))] = pc;
    }
    return params;
}

// An OPERATION connected to an INPUT port is context-determined by the port,
// like the RHS of an assignment to it (LRM 23.3.3.7 / 11.6): `.x(p + q)` on a
// 4-bit port keeps the carry of 2-bit operands and `.x(~p)` inverts four bits.
// Imported self-determined it was computed at its own width and zero-extended
// (YosysHQ/yosys#6629).  A concatenation is self-determined and stays so; the
// context only ever widens, so a port narrower than the actual changes nothing.
int UhdmImporter::port_actual_context_width(const UHDM::any* hc, RTLIL::Cell* cell,
                                            const std::string& port_name) {
    auto op = dynamic_cast<const UHDM::operation*>(hc);
    if (!op || !cell) return 0;
    int t = op->VpiOpType();
    if (t == vpiConcatOp || t == vpiMultiConcatOp || t == vpiNullOp) return 0;
    // VHDL has no expression context: an actual's width is its operator's
    // (numeric_std `unsigned + 1` is the unsigned's), and a port map must
    // already match the formal.
    if (is_vhdl_source(op)) return 0;
    RTLIL::Module* tm = design->module(cell->type);
    if (!tm) return 0;
    RTLIL::Wire* pw = tm->wire(RTLIL::escape_id(port_name));
    if (!pw || !pw->port_input || pw->port_output) return 0;
    return pw->width;
}

// A parameter with a declared TYPE is assigned its value like a variable of
// that type: the RHS is context-determined at the type's width (LRM 6.20.2,
// 11.6).  `localparam [3:0] P = 2'b11 + 2'b01` is 4, not the 2-bit sum's 0.
// Surelog folded such a RHS itself (keeping the carry by accident) until
// UHDM#1272 stopped folding a sized sum that overflows, which hands the
// operation to us (YosysHQ/yosys#6596).  An untyped parameter takes the RHS's
// own width, and a constant RHS is already sized: both stay self-determined.
int UhdmImporter::typed_param_context_width(const UHDM::any* param, const UHDM::any* rhs) {
    if (!rhs || rhs->UhdmType() != uhdmoperation) return 0;
    auto p = dynamic_cast<const UHDM::parameter*>(param);
    if (!p || !p->Typespec() || !p->Typespec()->Actual_typespec()) return 0;
    const UHDM::typespec* ts = p->Typespec()->Actual_typespec();
    switch (ts->UhdmType()) {
        case uhdmlogic_typespec:
        case uhdmbit_typespec:
        case uhdmint_typespec:
        case uhdminteger_typespec:
        case uhdmbyte_typespec:
        case uhdmshort_int_typespec:
        case uhdmlong_int_typespec:
            break;
        default:
            return 0;
    }
    int w = get_width_from_typespec(ts, current_instance);
    return (w > 0 && w <= 4096) ? w : 0;
}

YOSYS_NAMESPACE_END

