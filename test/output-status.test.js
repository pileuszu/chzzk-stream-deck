const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const test = require('node:test');
const vm = require('node:vm');

const script = fs.readFileSync(path.join(__dirname, '../js/modules/outputs.js'), 'utf8');
const reply = data => ({ ok: true, data });

test('a pre-command poll cannot overwrite the status returned after a command', async () => {
    let completePoll;
    let statusCalls = 0;
    const api = {
        status: () => ++statusCalls === 1
            ? new Promise(resolve => { completePoll = resolve; })
            : Promise.resolve(reply({ ndi: { running: true } })),
        action: async () => reply({ message: 'started' }),
    };
    const context = {
        window: { outputModules: api },
        document: { hidden: true, addEventListener() {} },
        setTimeout() {},
        clearTimeout() {},
    };
    const outputs = vm.runInNewContext(script + '\nnew OutputModuleCards()', context);
    context.document.hidden = false;
    const poll = outputs.refresh();
    assert.equal(await outputs.action('start-ndi'), true);
    completePoll(reply({ ndi: { running: false } }));
    await poll;
    assert.equal(outputs.state.ndi.running, true);
});
