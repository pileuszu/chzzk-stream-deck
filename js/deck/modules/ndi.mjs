import { OutputDeckModule } from './output.mjs';
import { InfoPopovers } from '../core/info-popovers.mjs';
import { CaptureSettings } from './capture-settings.mjs';

export class NdiDeckModule extends OutputDeckModule {
    constructor() {
        super({ id: 'ndi', label: 'NDI 송신', icon: 'send', accent: '#76dcf7', tint: '#183b47', eyebrow: 'NDI OUTPUT', description: '다른 PC로 보낼 NDI 송출과 상태를 관리합니다.' });
        this.sourceKey = 'ndi';
    }
    bind(context) {
        super.bind(context);
        this.element = document.getElementById(this.panel.id);
        this.info = new InfoPopovers(this.element, this.listeners.signal);
        this.form = document.getElementById('ndi-settings-form');
        const modes = [...this.element.querySelectorAll('[name="ndi-output-mode"]')];
        this.settings = new CaptureSettings(this.form, 'ndi', modes);
        const edit = () => {
            this.settings.edit();
            this.refresh(context);
        };
        this.listen(this.form, 'input', edit, context);
        this.listen(this.form, 'change', edit, context);
        modes.forEach(radio => this.listen(radio, 'change', edit, context));
        this.listen(this.form, 'submit', event => { event.preventDefault(); return this.save(context, Boolean(this.source(context)?.processRunning)); }, context);
        this.listen(document.getElementById('ndi-mode-save'), 'click', () => this.save(context, Boolean(this.source(context)?.processRunning)), context);
        this.listen(document.getElementById('ndi-mode-reset'), 'click', () => {
            this.settings.restore(this.source(context));
            this.refresh(context);
        }, context);
    }
    onLeave() { this.info.close(); }
    async save(context, apply) {
        const state = context.deck.outputs;
        if (!state?.supported || state.processError || state.busy || context.outputs?.busy ||
            !this.settings.isCurrent(this.source(context))) return false;
        const saved = await this.settings.save(apply, payload => context.outputs.configureNdi(payload), () => this.source(context));
        this.refresh(context);
        return saved;
    }
    async performAction(action, context) {
        if (!this.canPerform(action, context)) return;
        if (action === 'start-ndi' && this.settings?.dirty && !await this.save(context, false)) return;
        return super.performAction(action, context);
    }
    refresh(context) {
        super.refresh(context);
        if (!this.settings) return;
        const state = context.deck.outputs, ndi = this.source(context);
        this.settings.setDevices(context.outputs?.devices ?? null);
        const busy = Boolean(context.outputs?.busy || state?.busy);
        const savedMode = ndi?.config?.output_mode === 'audio_only' ? 'audio_only' : 'audio_video';
        this.settings.sync(ndi);
        const canEdit = Boolean(state?.supported && !state.processError && ndi?.built && ndi.revision && !busy);
        this.settings.render(canEdit);
        const audioDraft = this.settings.mode === 'audio_only', dirty = this.settings.dirty;
        const invalid = canEdit && !this.form.checkValidity();
        this.text('ndi-settings-help', invalid ? (this.settings.bufferBelowMinimum && !audioDraft ? '화면 + 소리 모드는 버퍼를 200 ms 이상으로 설정하세요.' : '숫자 범위와 오디오 보정값을 확인하세요.') : audioDraft ? '0 ms는 송신기의 추가 대기를 끕니다. 기기·네트워크·수신 버퍼 지연은 남습니다.' : '화면 번호는 1부터 · 보정 ＋는 소리를 늦춥니다.');
        this.element.dataset.invalid = String(invalid);
        const audioOnly = (ndi?.running ? ndi.output_mode : savedMode) === 'audio_only';
        if (audioOnly) {
            for (const id of ['video-live-fps', 'video-drops', 'video-size', 'video-fps']) this.text(id, '—');
            this.text('output-video-summary', '전송 안 함');
            this.text('output-fps-summary', '화면 캡처 꺼짐');
            this.text('sync-verified', '선택한 오디오 장치의 타이밍과 송출 버퍼를 사용합니다.');
        }
        this.text('ndi-buffer-note', audioOnly ? '오디오만 대기' : '화면·소리 함께 대기');
        const modeHint = document.getElementById('ndi-mode-hint');
        modeHint.textContent = dirty && ndi?.processRunning ? '변경을 적용하면 잠시 끊긴 뒤 다시 연결됩니다.' : '';
        modeHint.hidden = !modeHint.textContent;
        const receivers = ndi?.running ? ndi.receivers || 0 : 0;
        this.text('ndi-receivers', ndi?.running && !receivers ? '수신 대기 · 0대' : '수신기 ' + receivers + '대');
        const error = context.outputs?.lastErrorScope === 'ndi' ? context.outputs.lastError : '';
        if (error) this.text('output-module-note', error);
        const conflict = dirty && Boolean(ndi?.revision) && !this.settings.isCurrent(ndi);
        this.text('ndi-mode-status', busy ? '처리 중…' : conflict ? '저장값 변경됨' : dirty ? '미저장 변경' : '저장된 설정');
        const save = document.getElementById('ndi-mode-save');
        save.hidden = !dirty; save.disabled = !canEdit || conflict || invalid;
        save.textContent = ndi?.processRunning ? '변경 적용' : '설정 저장';
        const reset = document.getElementById('ndi-mode-reset'); reset.hidden = !dirty; reset.disabled = busy || !ndi?.revision;
        const start = this.element.querySelector('[data-output-action="start-ndi"]');
        start.textContent = dirty ? '저장하고 송출' : '송출 시작';
        if ((dirty && !this.settings.isCurrent(ndi)) || invalid) start.disabled = true;
    }
    canPerformOutput(action, state) {
        if (!state.ndi?.built) return false;
        if (action === 'start-ndi') return !state.ndi.processRunning && !state.local?.running && !state.camera?.processRunning;
        if (action === 'stop-ndi') return Boolean(state.ndi.processRunning);
        return false;
    }
    statusText(_state, ndi) {
        if (ndi?.running) {
            if (!ndi.healthy) return '캡처 확인 필요';
            return ndi.output_mode === 'audio_only' ? '소리 송출 중' : '화면 + 소리 송출 중';
        }
        if (ndi?.processRunning) return '다른 경로에서 실행 중';
        return ndi?.built ? '대기' : '빌드 필요';
    }
    note(state) {
        if (state?.camera?.processRunning) return '가상 카메라를 중지한 뒤 NDI 송신을 시작하세요.';
        if (state?.local?.running) return 'OBS 전달을 중지한 뒤 NDI 송신을 시작하세요.';
        const source = state?.ndi?.source || state?.ndi?.config?.name || 'A1 Desktop Sync';
        return 'NDI 수신 앱에서 ' + source + ' 소스를 선택하세요.';
    }
    configPath(state) { return state?.root ? state.root + '/sender.ini' : ''; }
}
