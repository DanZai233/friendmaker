import { spawnSync } from "node:child_process";
import { mkdtemp, readFile, rename, rm, symlink } from "node:fs/promises";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root = fileURLToPath(new URL("..", import.meta.url));
const output = path.join(root, "release", "s3");
const name = "Friend Maker S3";
const { version } = JSON.parse(await readFile(path.join(root, "package.json"), "utf8"));

function run(command, args) {
  const result = spawnSync(command, args, { cwd: root, stdio: "inherit" });
  if (result.error) throw result.error;
  if (result.status !== 0) throw new Error(`${path.basename(command)} failed (${result.signal ?? result.status}).`);
}

run(process.execPath, [
  path.join(root, "node_modules/electron-builder/cli.js"),
  "--config", "electron-builder.s3.cjs", "--mac", "dir", "--arm64", "--publish", "never",
  ...process.argv.slice(2),
]);

const stage = await mkdtemp(path.join(output, ".dmg-layout-"));
const temporary = stage + ".dmg";
try {
  const app = `${name}.app`;
  run("/usr/bin/ditto", [path.join(output, "mac-arm64", app), path.join(stage, app)]);
  await symlink("/Applications", path.join(stage, "Applications"));
  run("/usr/bin/hdiutil", ["create", "-quiet", "-volname", name, "-srcfolder", stage, "-format", "UDZO", temporary]);
  run("/usr/bin/hdiutil", ["verify", temporary]);
  const destination = path.join(output, `FriendMaker-S3-${version}-mac-arm64.dmg`);
  await rename(temporary, destination);
  console.log(destination);
} finally {
  await rm(stage, { recursive: true, force: true });
  await rm(temporary, { force: true });
}
