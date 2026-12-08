const { build } = require("./package.json");

module.exports = {
  ...build,
  appId: "com.friendmaker.s3",
  productName: "Friend Maker S3",
  artifactName: "FriendMaker-S3-${version}-mac-${arch}.${ext}",
  directories: { ...build.directories, output: "release/s3" },
  extraMetadata: { productName: "Friend Maker S3" },
  mac: {
    ...build.mac,
    extendInfo: {
      NSLocalNetworkUsageDescription: "Find ESP32-S3 drawing devices and upload drawings over your local network.",
      NSBonjourServices: ["_friendmaker-s3._tcp"],
    },
    identity: "-",
    forceCodeSigning: false,
    hardenedRuntime: false,
    notarize: false,
    target: ["dmg"],
  },
};
