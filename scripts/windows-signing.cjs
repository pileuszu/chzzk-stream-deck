const { build } = require('../package.json');

module.exports = {
    ...build,
    directories: { ...build.directories, output: 'dist/release' },
    // Write authentic product metadata before the binaries go to SignPath.
    afterPack: null,
    win: { ...build.win, signAndEditExecutable: true },
};
