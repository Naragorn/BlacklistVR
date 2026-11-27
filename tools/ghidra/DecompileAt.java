// Decompiles the functions at the given entry addresses and writes each as
// <output folder>/<address>.c. Works on a program imported without analysis:
// the code is disassembled and the function made first, so a handful of
// functions of a large executable are read in seconds.
//
//   analyzeHeadless <project folder> <project> -process <program> -noanalysis \
//       -scriptPath tools/ghidra -postScript DecompileAt.java <output folder> <address>...
//
// tools/decompile.sh wraps this.
//@category BlacklistVR

import java.io.File;
import java.io.PrintWriter;

import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.cmd.function.CreateFunctionCmd;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;

public class DecompileAt extends GhidraScript {
	@Override
	public void run() throws Exception {
		String[] args = getScriptArgs();
		if (args.length < 2) {
			println("usage: DecompileAt.java <output folder> <address>...");
			return;
		}
		File folder = new File(args[0]);
		folder.mkdirs();
		DecompInterface decompiler = new DecompInterface();
		decompiler.openProgram(currentProgram);
		for (int i = 1; i < args.length; i++) {
			Address entry = toAddr(Long.decode(args[i]));
			new DisassembleCommand(entry, null, true).applyTo(currentProgram, monitor);
			Function function = getFunctionAt(entry);
			if (function == null) {
				new CreateFunctionCmd(entry).applyTo(currentProgram, monitor);
				function = getFunctionAt(entry);
			}
			File target = new File(folder, String.format("0x%08x.c", entry.getOffset()));
			try (PrintWriter out = new PrintWriter(target, "UTF-8")) {
				if (function == null) {
					out.println("// no function could be made at " + entry);
					continue;
				}
				DecompileResults results = decompiler.decompileFunction(function, 180, monitor);
				out.println("// " + entry + "  body " + function.getBody().getMinAddress() + " - "
						+ function.getBody().getMaxAddress() + " (" + function.getBody().getNumAddresses() + " bytes)");
				if (results.decompileCompleted()) {
					out.print(results.getDecompiledFunction().getC());
				} else {
					out.println("// decompile failed: " + results.getErrorMessage());
				}
			}
			println("wrote " + target);
		}
		decompiler.dispose();
	}
}
