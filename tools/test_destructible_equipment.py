from pathlib import Path
import subprocess as sp,json,re
r=Path.cwd()
d=r/"out/windows-clang"
cmd=next(c["command"] for c in json.loads((d/"compile_commands.json").read_text()) if c["file"].endswith("/player_items.c"))
sp.run(cmd[:cmd.rindex(" -o ")]+' -o ../destructible_equipment_test.obj -c ../../tools/test_destructible_equipment.c',cwd=d,check=True)
lines=(d/"build.ninja").read_text().splitlines()
i=next(i for i,l in enumerate(lines) if l.startswith("build kf4.exe ") or l.startswith("build kf4.exe:"))
objs=lines[i].split(": ",1)[1].split(" | ")[0].split()[1:]
assert all(o.endswith(".obj") for o in objs)
libs=next(l.split(" = ",1)[1] for l in lines[i+1:i+12] if 'LINK_LIBRARIES =' in l)
main=next(o for o in objs if o.endswith("/main_host.c.obj"))
sp.run(["llvm-objcopy","--redefine-sym","main=kf4_host_main",main,"../lynn_host.obj"],cwd=d,check=True)
objs[objs.index(main)]="../lynn_host.obj"
rsp=d/"lynn_link.rsp"
rsp.write_text(" ".join(objs)+" ../destructible_equipment_test.obj "+libs+" -Wl,--wrap=Player_RecomputeStats,--wrap=Effect_FreePlayerWeaponKinds,--wrap=Player_PickChargingMagic,--wrap=Player_LoadArmModels,--wrap=File_IsLocked,--wrap=Input_StopRumble,--wrap=Sound_StopVoice -o destructible_equipment_test.exe")
sp.run(["clang++","@lynn_link.rsp"],cwd=d,check=True)
sp.run([str(d/"destructible_equipment_test.exe"),str(r.parent/"KingsFieldTAC")],cwd=d,check=True)
