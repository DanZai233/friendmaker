const { build } = require("./package.json");

module.exports = {
  ...build,
  appId: "com.friendmaker.s3",
  productName: "Friend Maker S3",
  artifactName: "FriendMaker-S3-${version}-mac-${arch}.${ext}",
  directories: { ...build.directories, output: "release/s3" },
  files: [
    ...build.files,
    "!dist/apps/desktop/src/web/static/*",
    "dist/apps/desktop/src/web/static/s3.{html,js,css}",
    "dist/apps/desktop/src/web/static/s3Status.js",
    "dist/apps/desktop/src/web/static/s3Cleanup.js",
    "dist/apps/desktop/src/web/static/s3I18n.js",
    "dist/apps/desktop/src/web/static/i18n-{runtime,templates}.js",
    "dist/apps/desktop/src/web/static/vendor/i18next.min.js",
    "dist/apps/desktop/src/web/static/drawing{Editor,Playback}.{js,css}",
    "dist/apps/desktop/src/web/static/drawing-templates/**/*",
  ],
  extraResources: [
    { from: "build/icon.png", to: "icon.png" },
    { from: "release/s3-resources", to: "s3" },
  ],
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
