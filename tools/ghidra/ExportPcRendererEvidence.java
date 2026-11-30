// Read-only analysis of the user's PC executable; all output must stay private.
// @category Recompilation
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import java.nio.file.*;
import java.nio.charset.StandardCharsets;
import java.util.LinkedHashMap;

public class ExportPcRendererEvidence extends GhidraScript {
    private final LinkedHashMap<Address,String> selected = new LinkedHashMap<>();
    private void select(Address at,String reason) {
        Function f=getFunctionContaining(at);
        if(f!=null)selected.merge(f.getEntryPoint(),reason,(a,b)->a+"; "+b);
    }
    @Override public void run() throws Exception {
        String[] args=getScriptArgs();
        if(args.length!=1)throw new IllegalArgumentException("Expected private output directory");
        if(!"de995c66c7388532942264aa2d9455ac5d10e254d0713aeacd3ea0690098878a".equalsIgnoreCase(currentProgram.getExecutableSHA256()))
            throw new IllegalArgumentException("This seed set requires the inventoried PC executable SHA-256");
        Path output=Paths.get(args[0]);Files.createDirectories(output);
        // Enumerate callers of the verified PC device global. An offset alone is
        // only a candidate COM slot: verify the object and arguments in assembly.
        var deviceUsers=new LinkedHashMap<Address,Function>();
        for(long global:new long[]{0x00913c48L,0x00913f5cL,0x00913f60L,0x0093deb4L,0x0093deb8L})
        for(var ref:getReferencesTo(toAddr(global))){
            Function f=getFunctionContaining(ref.getFromAddress());
            if(f!=null)deviceUsers.put(f.getEntryPoint(),f);
        }
        StringBuilder calls=new StringBuilder("// Device/buffer-global users; indirect calls require manual object validation.\n");
        for(var f:deviceUsers.values()){
            calls.append("function ").append(f.getEntryPoint()).append("\n");
            var instructions=currentProgram.getListing().getInstructions(f.getBody(),true);
            while(instructions.hasNext()){
                var ins=instructions.next();
                if(ins.getFlowType().isCall()&&ins.getFlowType().isComputed())
                    calls.append("  ").append(ins.getAddress()).append(" ").append(ins).append("\n");
            }
        }
        Files.writeString(output.resolve("device_calls.txt"),calls.toString(),StandardCharsets.UTF_8,StandardOpenOption.CREATE_NEW);
        String[] labels={"Begin Render Frame","Render frame pre","Render shadows",
            "Render pocks/blood/decals (ASort)","Render alpha objects","Render non-alpha objects",
            "Render sorted strips","Render alpha strips","Hud Render Phase 1","Hud Render Phase 2",
            "Failed to initialize Direct3D device","Failed to create Direct3D effect buffer",
            "The Punisher requires Direct3D T&L vertex processing","data\\shaders.vpp"};
        StringBuilder index=new StringBuilder("// PC renderer seed references, inferred from binary labels.\n");
        for(String label:labels){
            byte[] bytes=(label+"\0").getBytes(StandardCharsets.US_ASCII);
            Address at=currentProgram.getMemory().findBytes(currentProgram.getMinAddress(),currentProgram.getMaxAddress(),bytes,null,true,monitor);
            if(at==null){index.append("missing: ").append(label).append("\n");continue;}
            index.append(at).append(" ").append(label).append("\n");
            for(var ref:getReferencesTo(at)){
                index.append("  <- ").append(ref.getFromAddress()).append("\n");select(ref.getFromAddress(),label);
            }
        }
        // Verified PE32 IAT slot for this hash-gated local pun.exe inventory.
        for(var ref:getReferencesTo(toAddr(0x005f5294L))){
            select(ref.getFromAddress(),"Direct3DCreate8 IAT");
            Function thunk=getFunctionContaining(ref.getFromAddress());
            if(thunk!=null)for(var caller:getReferencesTo(thunk.getEntryPoint()))select(caller.getFromAddress(),"Direct3DCreate8 caller");
        }
        DecompInterface decompiler=new DecompInterface();
        if(!decompiler.openProgram(currentProgram))throw new IllegalStateException("Decompiler initialization failed");
        try {
            int number=0;
            for(var entry:selected.entrySet()){
                monitor.checkCancelled();if(number++>=32)break;
                Function f=getFunctionAt(entry.getKey());
                String name="pc_"+entry.getKey().toString();
                index.append(name).append(" ").append(entry.getValue()).append("\n");
                StringBuilder text=new StringBuilder("// "+entry.getValue()+" @ "+entry.getKey()+"\n");
                var result=decompiler.decompileFunction(f,30,monitor);
                if(result.decompileCompleted())text.append(result.getDecompiledFunction().getC());
                else text.append("// incomplete: ").append(result.getErrorMessage());
                text.append("\n// Instructions\n");
                var instructions=currentProgram.getListing().getInstructions(f.getBody(),true);int count=0;
                while(instructions.hasNext()&&count++<4000){var ins=instructions.next();text.append("// ").append(ins.getAddress()).append("  ").append(ins).append("\n");}
                Files.writeString(output.resolve(name+".txt"),text.toString(),StandardCharsets.UTF_8,StandardOpenOption.CREATE_NEW);
                println("Exported "+name+": "+entry.getValue());
            }
        } finally {decompiler.dispose();}
        Files.writeString(output.resolve("index.txt"),index.toString(),StandardCharsets.UTF_8,StandardOpenOption.CREATE_NEW);
    }
}
