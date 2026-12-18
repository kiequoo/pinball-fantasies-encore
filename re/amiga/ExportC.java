import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import java.io.*;

public class ExportC extends GhidraScript {
  @Override public void run() throws Exception {
    String out = getScriptArgs()[0];
    DecompInterface di = new DecompInterface();
    di.openProgram(currentProgram);
    PrintWriter w = new PrintWriter(new FileWriter(out));
    PrintWriter l = new PrintWriter(new FileWriter(out + ".funcs"));
    int n = 0;
    for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
      n++;
      l.println(f.getEntryPoint() + " " + f.getName() + " " + f.getBody().getNumAddresses());
      DecompileResults r = di.decompileFunction(f, 30, monitor);
      if (r.decompileCompleted()) w.println("// " + f.getEntryPoint() + "\n" + r.getDecompiledFunction().getC());
    }
    w.close(); l.close();
    println("functions: " + n);
  }
}
