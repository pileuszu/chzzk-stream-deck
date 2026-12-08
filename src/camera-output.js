const fs = require('node:fs');
const path = require('node:path');
const { createHash } = require('node:crypto');
const settings = require('./local-capture');
const pause = () => new Promise(resolve => setTimeout(resolve, 150));
const fields = ['width', 'height', 'fps', 'monitor', 'buffer_ms'];

class CameraOutput {
    constructor(controller, programData, readStatus, readJson) {
        this.controller = controller;
        this.file = path.join(controller.root, 'camera-capture.ini');
        this.log = path.join(controller.root, 'logs', 'camera', 'status.json');
        this.registration = path.join(programData || '', 'CHZZK Stream Deck', 'Camera', 'installed.json');
        this.readStatus = readStatus;
        this.readJson = readJson;
    }

    executable() {
        const root = this.controller.root;
        return ['build/Release', 'build-obs/Release'].map(folder => path.join(root, folder, 'a1-camera-host.exe'))
            .filter(file => fs.existsSync(file) && fs.existsSync(path.join(path.dirname(file), 'chzzk-camera.dll')))
            .sort((a, b) => fs.statSync(b).mtimeMs - fs.statSync(a).mtimeMs)[0];
    }

    snapshot() {
        const current = settings.snapshot(this.file);
        return current.text ? current : this.controller.configSnapshot(path.join(this.controller.root, 'local-capture.ini'));
    }

    state(names) {
        const processRunning = names.has('a1-camera-host.exe');
        const exe = this.executable();
        const registration = this.readJson(this.registration);
        const installed = Boolean(registration?.version === 1 && registration.dll && fs.existsSync(registration.dll));
        const draft = this.snapshot();
        const config = {};
        for (const line of draft.text.split(/\r?\n/)) {
            const [key, value] = line.split('=').map(part => part.trim());
            if (fields.includes(key)) config[key] = value;
        }
        if (!config.buffer_ms || Number(config.buffer_ms) < 200) config.buffer_ms = '200';
        return { ...this.readStatus(this.log, processRunning), processRunning, built: Boolean(exe), installed,
            revision: draft.revision, config };
    }

    serialize(values) {
        if (!values || Object.keys(values).some(key => !fields.includes(key))) throw new Error('영상 설정을 확인해 주세요.');
        settings.validateSettings({ ...values, audio_offset_ms: 0 });
        return fields.map(key => key + '=' + values[key]).join('\n') + '\n';
    }

    async command(action, state) {
        if (action === 'stop-camera') {
            if (!state.camera.processRunning) return { message: '가상 카메라가 중지되어 있습니다.' };
            await this.stop();
            return { message: '가상 카메라를 중지했습니다.' };
        }
        if (!state.camera.built) throw new Error('npm run build:native로 가상 카메라를 빌드해 주세요.');
        if (state.camera.processRunning) return { message: '가상 카메라가 실행 중입니다.' };
        if (state.ndi.processRunning || state.local.running) throw new Error('현재 실행 중인 캡처를 먼저 중지해 주세요.');
        if (!state.camera.installed) await this.controller.runScript('Install-Camera.ps1', [], 120000);
        const defaults = { width: 1920, height: 1080, fps: 30, monitor: 0, buffer_ms: 200 };
        const values = Object.fromEntries(fields.map(key => [key, Number(state.camera.config[key] ?? defaults[key])]));
        const text = this.serialize(values);
        const devices = await this.controller.devices();
        if (!devices.monitors.some(display => display.index === values.monitor)) throw new Error('연결된 캡처 화면을 다시 선택해 주세요.');
        if (!fs.existsSync(this.file)) settings.atomicWrite(this.file, text);
        await this.start();
        return { message: '가상 카메라를 시작했습니다. Discord에서 CHZZK Buffered Camera를 선택하세요.' };
    }

    async save(payload, state) {
        if (!payload || typeof payload.apply !== 'boolean' || payload.revision !== state.camera.revision)
            throw new Error('저장된 설정을 다시 불러와 주세요.');
        const text = this.serialize(payload.values);
        if (payload.apply) {
            if (!state.camera.processRunning || state.ndi.processRunning) throw new Error('가상 카메라 실행 상태를 확인해 주세요.');
            const devices = await this.controller.devices();
            if (!devices.monitors.some(display => display.index === payload.values.monitor)) throw new Error('연결된 캡처 화면을 다시 선택해 주세요.');
            await this.stop();
        }
        settings.atomicWrite(this.file, text);
        if (payload.apply) await this.start();
        return { message: payload.apply ? '가상 카메라 설정을 적용했습니다.' : '가상 카메라 설정을 저장했습니다.' };
    }

    async start() {
        const exe = this.executable();
        if (!exe) throw new Error('가상 카메라 실행 파일이 없습니다.');
        await this.controller.runScript('Start-Camera.ps1', ['-CameraExe', exe]);
        const deadline = Date.now() + 7500;
        while (Date.now() < deadline) {
            const status = this.readStatus(this.log, true);
            if (status.running && status.healthy) return;
            if (status.fresh && status.running === false && this.readJson(this.log)?.running === false) break;
            await pause();
        }
        let error = '';
        try { error = fs.readFileSync(path.join(path.dirname(this.log), 'run-error.log'), 'utf8').trim(); } catch {}
        await this.stop();
        throw new Error(error || '가상 카메라에서 영상 공급을 확인하지 못했습니다.');
    }

    async stop() {
        const exe = this.executable();
        if (!exe) throw new Error('가상 카메라 실행 파일이 없습니다.');
        try { await this.controller.execute(exe, ['--stop'], { windowsHide: true, timeout: 5000 }); }
        catch (error) { if ((await this.controller.processes()).has('a1-camera-host.exe')) throw error; }
        const deadline = Date.now() + 8000;
        while ((await this.controller.processes()).has('a1-camera-host.exe')) {
            if (Date.now() >= deadline) throw new Error('가상 카메라가 아직 종료되지 않았습니다.');
            await pause();
        }
    }
}

module.exports = { CameraOutput };
