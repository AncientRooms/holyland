from pathlib import Path
import subprocess as sp,json,re
r=Path.cwd()
d=r/"out/windows-clang"
cmd=next(c["command"] for c in json.loads((d/"compile_commands.json").read_text()) if c["file"].endswith("/player_items.c"))
sp.run(cmd[:cmd.rindex(" -o ")]+' -o ../npc_pools_test.obj -c ../../tools/test_generated_npc_trades.c',cwd=d,check=True)
lines=(d/"build.ninja").read_text().splitlines()
i=next(i for i,l in enumerate(lines) if l.startswith("build kf4.exe ") or l.startswith("build kf4.exe:"))
objs=lines[i].split(": ",1)[1].split(" | ")[0].split()[1:]
assert all(o.endswith(".obj") for o in objs)
libs=next(l.split(" = ",1)[1] for l in lines[i+1:i+12] if 'LINK_LIBRARIES =' in l)
main=next(o for o in objs if o.endswith("/main_host.c.obj"))
sp.run(["llvm-objcopy","--redefine-sym","main=kf4_host_main",main,"../lynn_host.obj"],cwd=d,check=True)
objs[objs.index(main)]="../lynn_host.obj"
rsp=d/"lynn_link.rsp"
rsp.write_text(" ".join(objs)+" ../npc_pools_test.obj "+libs+" -Wl,--wrap=Message_OpenBox,--wrap=Packet_Alloc,--wrap=Packet_AppendToChain,--wrap=TextureTable_QueueAll,--wrap=GsDraw_QueueTexFlush,--wrap=Widescreen_Mark,--wrap=Timer_GetTicks,--wrap=Script_Start -o npc_pools_test.exe")
sp.run(["clang++","@lynn_link.rsp"],cwd=d,check=True)
sp.run([str(d/"npc_pools_test.exe"),str(r.parent/"KingsFieldTAC")],cwd=d,check=True)
