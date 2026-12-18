import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import java.io.*;

public class ExportC extends GhidraScript {
  @Override public void run() throws Exception {
    String[] a = getScriptArgs();
    String out = a[0];
    // More arguments: addresses (hex) of code the analysis did not reach (state routines,
    // trigger handlers): each is disassembled and made a function before the export.
    for (int i = 1; i < a.length; i++) {
      ghidra.program.model.address.Address ad = toAddr(Long.parseLong(a[i], 16));
      disassemble(ad);
      if (getFunctionAt(ad) == null) createFunction(ad, null);
    }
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
