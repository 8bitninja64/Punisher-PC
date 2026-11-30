// Read-only bounded audit of immediate NV2A inline-method/header candidates.
// Arguments: new private JSON output path. Does not establish dynamic reachability.
// @category Recompilation
import ghidra.app.script.GhidraScript;
import ghidra.program.model.scalar.Scalar;
import com.google.gson.GsonBuilder;
import java.nio.file.*;
import java.util.*;
public class AuditInlineHeaders extends GhidraScript {
 public void run() throws Exception {
  String[] args=getScriptArgs();if(args.length!=1)throw new IllegalArgumentException("Expected output path");
  var hits=new ArrayList<Object>();long scanned=0;
  var iterator=currentProgram.getListing().getInstructions(true);
  while(iterator.hasNext()){
   monitor.checkCancelled();var instruction=iterator.next();++scanned;
   for(int operand=0;operand<instruction.getNumOperands();++operand)for(Object object:instruction.getOpObjects(operand)){
    if(!(object instanceof Scalar))continue;
    long value=((Scalar)object).getUnsignedValue();
    if(value>0xffffffffL||(value&0x1fff)!=0x1818)continue;
    var row=new LinkedHashMap<String,Object>();row.put("address",instruction.getAddress().toString());row.put("instruction",instruction.toString());row.put("value",value);
    var function=getFunctionContaining(instruction.getAddress());row.put("function",function==null?null:function.getName());
    hits.add(row);if(hits.size()>256)throw new IllegalStateException("Candidate limit exceeded");
   }
  }
  var result=new LinkedHashMap<String,Object>();result.put("program",currentProgram.getName());result.put("instructions_scanned",scanned);result.put("candidates",hits);
  result.put("scope","Existing disassembled instructions only. Low-bit matches include false positives. Computed headers/data tables and unanalysed code are not excluded.");
  Files.writeString(Paths.get(args[0]),new GsonBuilder().setPrettyPrinting().create().toJson(result),StandardOpenOption.CREATE_NEW);
  println("Inline candidates: "+hits.size()+" / instructions: "+scanned);
 }
}
