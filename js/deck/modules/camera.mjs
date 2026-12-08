import { OutputDeckModule } from './output.mjs';
import { CaptureSettings } from './capture-settings.mjs';

const panel = {
    id: 'camera-capture-panel', view: 'camera',
    html: `<section id="camera-capture-panel" class="module-screen local-capture-panel" data-deck-view="camera" hidden>
<form id="camera-form">
<div class="panel-body">
<div class="capture-workspace">
<div class="capture-controls">
<div class="field-grid">
<label class="field">해상도<select id="camera-resolution"><option value="1280x720">1280 × 720 · HD</option><option value="1920x1080">1920 × 1080 · FHD</option><option value="2560x1440">2560 × 1440 · QHD</option><option value="3840x2160">3840 × 2160 · UHD</option><option value="custom">직접 입력</option></select></label>
<label class="field">FPS<select id="camera-fps"><option value="30">30 FPS</option><option value="60">60 FPS</option></select></label>
</div>
<div id="camera-custom-size" class="field-grid" hidden>
<label class="field">가로<input id="camera-width" type="number" min="320" max="3840" step="2" required></label>
<label class="field">세로<input id="camera-height" type="number" min="180" max="2160" required></label>
</div>
<div class="field-grid">
<label class="field">캡처 화면<select id="camera-monitor" required></select></label>
<label class="field">영상 버퍼 · ms<input id="camera-buffer" type="number" min="200" max="2000" required></label>
</div>
</div>
<aside class="capture-next-card">
<span id="camera-state" class="connection-status" role="status"></span>
<h2>CHZZK Buffered Camera</h2>
<p>Discord에서 기기 공유로 이 카메라를 고르고, 공유 오디오는 B2를 선택하세요.</p>
<p>영상 버퍼는 카메라 영상에만 적용됩니다.</p>
</aside>
</div>
</div>
<footer class="panel-footer">
<button id="camera-toggle" class="primary-button" type="button">카메라 시작</button>
<div class="footer-actions">
<button id="camera-reload" class="text-button" type="button">되돌리기</button>
<button id="camera-save" class="secondary-button" type="submit">저장</button>
</div>
</footer>
</form></section>`
};

export class CameraDeckModule extends OutputDeckModule {
    constructor() {
        super({ id: 'camera', label: '가상 카메라', icon: 'monitor', panel,
            description: '버퍼를 적용한 모니터 영상을 가상 카메라로 출력합니다.' });
        this.sourceKey = 'camera';
    }

    bind(context) {
        const byId = id => document.getElementById('camera-' + id);
        this.elements = Object.fromEntries(['form', 'state', 'toggle', 'save', 'reload'].map(id => [id, byId(id)]));
        const { form, toggle, reload } = this.elements;
        this.settings = new CaptureSettings(form, 'camera');
        const edit = () => { this.settings.edit(); this.refresh(context); };
        this.listen(form, 'input', edit, context);
        this.listen(form, 'change', edit, context);
        this.listen(form, 'submit', event => {
            event.preventDefault();
            return this.save(context, Boolean(this.source(context)?.processRunning));
        }, context);
        this.listen(reload, 'click', () => { this.settings.restore(this.source(context)); this.refresh(context); }, context);
        this.listen(toggle, 'click', async () => {
            const action = this.source(context)?.processRunning ? 'stop-camera' : 'start-camera';
            if (!this.canPerform(action, context)) return;
            if (action === 'start-camera' && this.settings.dirty && !await this.save(context, false)) return;
            return this.performAction(action, context);
        }, context);
    }

    canPerformOutput(action, state) {
        if (action === 'stop-camera') return Boolean(state.camera?.processRunning);
        return action === 'start-camera' && Boolean(state.camera?.built && !state.camera.processRunning &&
            !state.ndi?.processRunning && !state.local?.running);
    }

    save(context, apply) {
        if (!this.settings.isCurrent(this.source(context))) return false;
        return this.settings.save(apply, payload => context.outputs.configureCamera(payload), () => this.source(context));
    }

    refresh(context) {
        if (!this.elements) return;
        const source = this.source(context);
        this.settings.setDevices(context.outputs?.devices ?? null);
        this.settings.sync(source);
        const state = context.deck.outputs;
        const busy = state?.busy || context.outputs?.busy;
        const editable = !busy && Boolean(source?.revision);
        const { toggle, save, reload, state: status } = this.elements;
        status.textContent = this.availability(context)?.label ??
            (busy ? '처리 중' : source?.running && source.healthy ? '영상 공급 중' :
                source?.processRunning ? '영상 대기 중' : source?.built ? '대기' : '카메라 빌드 필요');
        status.dataset.state = source?.running && source.healthy ? 'on' : 'off';
        toggle.textContent = source?.processRunning ? '카메라 중지' : source?.installed ? '카메라 시작' : '등록하고 시작';
        toggle.disabled = !this.canPerform(source?.processRunning ? 'stop-camera' : 'start-camera', context);
        save.textContent = source?.processRunning ? '저장 후 적용' : '저장';
        save.disabled = !editable || !this.settings.dirty || !this.settings.isCurrent(source);
        reload.disabled = !editable || !this.settings.dirty;
        this.settings.render(editable);
    }
}
