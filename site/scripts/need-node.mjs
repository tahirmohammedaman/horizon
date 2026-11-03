// Run before every site script: Astro 7 and the scripts' TypeScript imports
// need node 22.12 or newer (.node-version pins 22.23.4). Plain JavaScript,
// no imports, so it runs on any node and can say what is wrong.
const [major, minor] = process.versions.node.split(".").map(Number);
if (major < 22 || (major === 22 && minor < 12)) {
  console.error(
    `\nThe site needs node 22.12 or newer; this shell has ${process.version}.\n` +
      `With fnm: run "fnm use" in site/ (it reads .node-version), or load fnm in\n` +
      `your shell profile so it switches on cd:\n` +
      `  fnm env --use-on-cd --shell powershell | Out-String | Invoke-Expression\n`,
  );
  process.exit(1);
}
