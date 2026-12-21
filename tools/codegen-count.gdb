# G0 : compte le code natif généré par Mono pendant un run (PHASE0.md, étape 6).
# Usage : PKPROBE_ALLOW_SIGNALS=1 gdb -q -batch -x tools/codegen-count.gdb \
#           --args build/dev/host/pkprobe build/dev/run/Battery Battery.dll
# Les compteurs « breakpoint already hit N times » s'affichent à la fin.
set pagination off
handle SIGXCPU SIGPWR SIGUSR1 SIGUSR2 nostop noprint
break mini_method_compile
commands
silent
printf "JIT %s\n", mono_method_full_name(method, 1)
continue
end
break mono_arch_get_interp_to_native_trampoline
commands
silent
continue
end
break mono_arch_get_native_to_interp_trampoline
commands
silent
continue
end
break mono_create_ftnptr_arg_trampoline
commands
silent
continue
end
break mono_arch_create_specific_trampoline
commands
silent
continue
end
break mono_arch_create_generic_trampoline
commands
silent
continue
end
run
info breakpoints
