# v3.0.1 빌드와 GitHub Release

통합 스트림덱의 버전은 `3.0.1`, 대응 태그는 `v3.0.1`입니다. 앱 버전은 `package.json`과 `package-lock.json`에서 함께 관리합니다.

## 로컬 빌드

Windows x64, Node.js 24, Python 3, Visual Studio 2022 C++ Build Tools, Windows SDK, CMake 3.24 이상이 필요합니다. 최초 빌드는 npm/Electron/OBS 헤더 다운로드를 위해 인터넷 연결이 필요합니다.

```powershell
npm ci
npm run build:release
```

`build:release`는 버전·잠금 파일 확인 → Node 테스트 → OBS 등록·이전 테스트 → 두 네이티브 모듈 빌드·C++ 테스트 → 포터블 패키징 → 배포 구성 확인·SHA-256 생성 순서로 동작합니다. 실패한 단계가 있으면 뒤 단계로 넘어가지 않습니다. 이 명령은 로컬 파일만 만들며 GitHub에 게시하지 않습니다.

| 생성 파일 | 용도 |
|---|---|
| `dist/release/CHZZK-Stream-Deck-3.0.1-win-x64-portable.exe` | 사용자가 다운로드할 포터블 실행 파일 |
| `dist/release/SHA256SUMS.txt` | 실행 파일의 SHA-256 |
| `dist/release/RELEASE-NOTES.md` | Release 본문 |
| `dist/release/win-unpacked/` | 빌드 중 생성하는 전체 앱 폴더 |

별도의 NDI 실행 파일이나 OBS DLL을 사용자에게 따로 전달할 필요는 없습니다. 앱에 두 모듈과 대응 소스·라이선스가 포함됩니다. 캡처에는 Voicemeeter, NDI 송신에는 NDI 런타임, 로컬 캡처에는 OBS가 별도로 필요합니다. 앱의 OBS 자동 연결에는 Python이 필요하지 않습니다. Python은 소스 빌드·테스트와 수동 등록 도구를 사용할 때 필요합니다.

개인 `sender.ini`·`local-capture.ini`, 로그·녹화·백업은 포함하지 않습니다. 배포 기본값은 `sender.example.ini`에서 가져옵니다. 패키징 검사에서 모듈 누락이나 개인 설정 포함을 발견하면 실패합니다.

## Windows 배포 서명 설정

1. [SignPath Foundation](https://signpath.org/apply)에 프로젝트 심사를 신청합니다. 신청 자료로 [공개 저장소](https://github.com/pileuszu/chzzk-stream-deck), [기존 Windows 배포본](https://github.com/pileuszu/chzzk-stream-deck/releases/tag/v3.0.1), [서명 정책](../README.md#code-signing-policy)을 사용할 수 있습니다. SDK 헤더의 사용 목적 제한과 Unicorn 테마 이미지의 출처·재배포 조건을 심사 전에 확인합니다. [SignPath 심사 조건](https://signpath.org/terms) · [Voicemeeter SDK 라이선스](https://github.com/vburel2018/Voicemeeter-SDK/blob/main/LICENSE)
2. 승인 후 GitHub App을 이 저장소에 연결합니다. SignPath 프로젝트의 신뢰 빌드 시스템을 GitHub.com으로 지정하고, 저장소 출처를 확인하는 릴리스 서명 정책에 승인자를 등록합니다. [GitHub 연동 문서](https://docs.signpath.io/trusted-build-systems/github)
3. SignPath에 `windows-runtime`과 `windows-portable` 아티팩트 구성을 추가하고 각각 [.github/signpath의 XML](../.github/signpath)을 등록합니다.
4. GitHub의 `windows-signing` 환경에 Variables `SIGNPATH_ORGANIZATION_ID`, `SIGNPATH_PROJECT_SLUG`, `SIGNPATH_SIGNING_POLICY_SLUG`를 등록하고, Secret `SIGNPATH_API_TOKEN`을 저장합니다.

공개 릴리스는 GitHub 호스팅 Windows 러너에서 빌드합니다. 앱 EXE·NDI 송신기 EXE·OBS 플러그인 DLL을 먼저 서명하고, 서명된 파일을 넣어 만든 포터블 EXE를 두 번째 요청으로 서명합니다. 두 요청을 워크플로우 실행 중에 각각 승인합니다. 마지막 단계에서 네 파일의 Authenticode 서명·타임스탬프·게시자를 검증하고 SHA-256을 계산합니다. `npm run build:release`는 개발용 무서명 빌드입니다.

## GitHub에 게시

1. v3.0.1에 포함할 코드·빌드 설정을 검토하고 커밋·푸시합니다. 빌드 파일은 추가하지 않습니다.
2. 배포할 커밋에서 태그를 생성하고 푸시합니다.

```powershell
git tag -a v3.0.1 -m "CHZZK Stream Deck v3.0.1"
git push origin v3.0.1
```

3. Actions의 **Publish Release**를 확인합니다. Windows 러너가 태그의 코드로 테스트와 네이티브 빌드를 실행하고 SignPath 요청을 순서대로 제출합니다. 태그가 앱 버전과 다르거나 서명 검증에 실패하면 게시 단계가 실행되지 않습니다.
4. 빌드·검증 성공 후 별도의 게시 작업이 아티팩트를 받아 SHA-256을 확인하고 Release를 생성합니다. EXE와 `SHA256SUMS.txt`가 첨부되고 안내문이 본문에 들어갑니다. `-beta.1` 같은 사전 버전 태그는 prerelease로 표시됩니다.

GitHub가 만드는 Source code ZIP/tar.gz는 소스용입니다. 사용자는 Assets에서 `CHZZK-Stream-Deck-...-portable.exe`를 받으면 됩니다. [GitHub의 Release와 태그 설명](https://docs.github.com/en/repositories/releasing-projects-on-github/about-releases).

## 자동화와 재실행

- `build.yml`: main/develop 푸시·수동 빌드·다른 워크플로우 호출이 공유하는 Windows 빌드. 실행 파일은 Actions 아티팩트로 14일 보관합니다.
- `build-pr.yml`: PR에서도 같은 전체 빌드를 실행합니다. PR 코드는 게시 권한을 받지 않습니다.
- `build-release.yml`: `v*` 태그 푸시 또는 수동으로 지정한 **기존 태그**를 빌드하고 게시합니다. 수동 실행은 브랜치의 최신 코드가 아니라 입력한 태그의 코드를 빌드합니다.

빌드에 실패하면 같은 태그를 실행 ref로 선택해 다시 빌드할 수 있습니다. 이미 게시된 버전은 새 태그로 갱신합니다.

다음 패치 버전은 `npm version patch --no-git-tag-version`으로 두 버전 파일을 함께 올린 뒤 변경사항을 커밋하고 새 태그를 푸시합니다. 태그가 원격에 없으면 게시 단계의 `--verify-tag`가 Release 생성을 거절합니다.

빌드 작업은 `contents: read`, 게시 작업만 `contents: write`를 사용합니다. GitHub가 제공하는 `GITHUB_TOKEN`을 사용하며 개인 토큰이나 PR 승인 권한은 필요하지 않습니다. 조직 정책이 게시를 막는 경우에는 해당 정책을 확인하세요. [GitHub 토큰 권한 안내](https://docs.github.com/en/actions/tutorials/authenticate-with-github_token).

## Git에는 무엇을 올리는가

소스, 아이콘·폰트, 기본 설정, package/lock 파일, 테스트, 빌드 스크립트와 워크플로우를 커밋합니다. `dist/`, `native-runtime/`, 네이티브 빌드 폴더, 개인 설정과 `.local-backups/`는 `.gitignore` 대상입니다. Git에서 무시되는 파일도 Release 첨부 파일로는 업로드할 수 있습니다.

## macOS 로컬 서명 빌드

Apple Silicon Mac에 `Developer ID Application` 인증서와 개인 키를 설치한 뒤 인증서 이름을 `CSC_NAME`으로 지정합니다. `xcrun notarytool store-credentials`로 만든 프로필 이름을 `APPLE_KEYCHAIN_PROFILE`로 지정하고 `npm run build:mac:signed`를 실행합니다. 결과는 `dist/mac-signed`에 생성되며, 명령은 앱 번들의 서명과 스테이플된 공증 티켓을 검증합니다. [Apple 공증 가이드](https://developer.apple.com/documentation/security/notarizing-macos-software-before-distribution)
