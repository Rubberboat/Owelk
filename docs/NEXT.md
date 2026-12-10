# 다음 개발

구현 이력은 git 로그와 [STATUS.md](STATUS.md)를 참고하세요. 아래는 남은 작업만 적습니다. 가볍고 빠름을 먼저 지키고, 실사용 불편을 기획서 순서보다 먼저 처리합니다.

## 0. 2026-12-10 묶음: 먼저 빌드와 테스트

- 이 묶음(커밋 13개, docs/STATUS.md 맨 위)은 빌드·테스트 없이 작성됨. `cmake --build build --parallel 6`, `ctest --test-dir build --output-on-failure`를 돌리고 컴파일 오류나 실패한 테스트를 고친 뒤에 사용.
- 특히 확인할 것: syncTakesADeletedPapersPdfOutOfTheFolder(공유 폴더의 파일을 지우는 코드), deletingForGoodStartsThePdfAfresh, aPaperCanBeDeletedWithItsFile.
- 실제 데스크톱에서 확인: Show in Finder가 파일을 선택하는지(macOS Finder, Windows 탐색기, Linux 파일 관리자), Delete Paper and Its File… 뒤 파일이 시스템 휴지통에 있는지, `tools/install-local.sh` 설치 뒤 앱을 끈 상태에서 Dock·Finder 아이콘.
- 원본의 a420450(옛 파일 이름이 다른 PDF를 가로채지 않음, 완전 삭제 시 재연결 기록 정리)은 아직 가져오지 않음: 21f014a의 `forgetRelinksTo`가 여기 없음.

## 1. 실사용 확인 (사용자)

- Word·한글 열기: LibreOffice를 설치(`brew install --cask libreoffice`)한 뒤 실제 .docx·.hwp·.hwpx를 끌어다 놓아 모양(표·글꼴·그림)을 확인. 안 맞는 부분을 알려 주면 변환 설정을 고침. 기존 글자 고치기·양식 채우기·쪽 관리는 아직 없음.
- 데스크톱 펫(알맹이): 실제 데스크톱에서 Settings › Appearance › Desktop pet을 켜고 `OWELK_PET_PACE=30`으로 실행해 모든 행동을 확인: 포즈가 바뀔 때의 부드러움(다크 테마의 흰 테두리 포함)과 걷기·우다다(우다다 때 화면 밖으로 나갔다 돌아오기)의 속도, 클릭하면 벌떡 일어나고 Owelk는 앞으로 오지 않는지(더블클릭만 Owelk, 우클릭 메뉴도 동작하는지), 캣타워를 끌어 옮기기(자는 동안·다른 높이·다른 모니터, Only while it sleeps), 끌어서 옮긴 높이에서 걷기, 클릭이 투명한 부분을 통과하는지, Command+H·화면 잠금 중 멈춤. Windows·Linux의 화면 잠금 감지는 아직 없음.
- 새 Researchers and institutions: 실제 연구자 동명이인·기관 이름/한글 번역 후보를 확인하고, 팔로우 후 Check Now에서 날짜·출처 필터·공개 PDF를 확인. API 제한 시 표시된 대기 시간 또는 선택적인 OpenAlex 키로 재시도. 기관별 수집은 하위 기관도 포함하므로 넓은 기관을 팔로우하면 출처당 편수 제한으로 일부 논문만 표시됨.

- 한글 검색: 실제 연구자 이름의 영문 표기와 동명이인 후보, 전문 분야 용어, 설정된 AI의 자동 검색어 번역 품질 확인. 드문 이름·용어 중 빠지는 사례를 모아 변환 후보를 보완.

- People: 실제 Semantic Scholar 환경에서 단일 조회·영문 후보 선택·429 대기 후 재검색 및 웹 검색 대안을 확인. 이름 유사도 상위 5명의 소속·홈페이지·Paper List로 동명이인을 구분하고, 기본 브라우저에서 링크가 열리는지 Windows/macOS 실사용 확인.

- GitHub에 push해 CI(Ubuntu·Windows·macOS) 결과 확인 → 실패 로그를 주면 고칩니다.
- Linux·Windows에서 실제 실행: 키 저장(키링·자격 증명 관리자), 파일 대화상자, 단축키 기본값.
- 인쇄: PDF 상단 프린터 버튼, File › Print PDF, ⌘/Ctrl+P로 실제 프린터·PDF로 저장 확인. 집중 읽기·분할 화면에서 선택한 논문이 인쇄되는지 확인. 주석 포함 PDF를 미리보기·Acrobat·Okular에서 열어 보기.
- 의미 검색: Ollama `nomic-embed-text` 또는 OpenAI 키로 켜고 검색·관련 논문 확인.
- OCR: Tesseract 설치 후 스캔 PDF 검색.
- 백업 → 복원 → 재시작, 암호 PDF 열기·기억.
- 실제 AI 키로 답변·추론 강도·Fast, 기관 PDF 다운로드, 트랙패드·마우스 버튼.
- 동기화: Mac(Google Drive for desktop)과 Ubuntu(rclone·Insync)에서 같은 폴더를 골라 논문·주석·노트가 오가는지, 같은 노트를 양쪽에서 고쳤을 때 나중 것이 남는지.

## 1-1. 구조 단순화 후속

- 실사용 확인: 업그레이드 후 예전 Workspaces·Captures가 Collection·주석·노트로 잘 바뀌었는지, Document 패널 Annotations에서 코멘트 쓰기, 논문 옆 새 노트, Library Trash.
- Library 패널의 폴더 탐색을 남길지(사용자 결정 대기). Annotations 목록에 영역 주석의 작은 그림 보여 주기.
- 세션 버전 1(분할 두 개 시절) 변환 코드 정리 여부.

## 2. 디자인 후속

- 실제 화면에서 테마 7종·글자 크기 11/17·Dark pages 확인 후 색 미세 조정.
- 웹 페이지 자체의 다크 모드(WebEngine), 썸네일의 Dark pages, 검색 결과 행의 우클릭(논문 메뉴).

## 3. 읽기 품질

- 새 읽기 보조 실사용 확인: Paper Guide의 인용 정확도·한계 구분(실제 AI 모델), F8/⌘·Ctrl+Shift+F의 전체 화면·패널 복원, 위쪽 임시 바의 노치·마우스 동작, 단 맞춤·Reading Bar·고정 카드의 트랙패드 동작. Reading Checkpoint는 현재 컴퓨터에만 저장하며 동기화는 별도 범위입니다.

- 원문 이동 확인창: 실제 데스크톱에서 AI 인용·노트 링크·PDF 참조의 취소/이동/뒤로 가기 흐름 확인.

- 실제 큰 PDF·여러 분할에서 초기 표시·스크롤·선택 지연, GPU 프레임, 메모리 측정.
- 테스트 중 리더가 닫힌 뒤 실행되는 지연 호출 경고(`PdfCanvas.qml` `refreshHighlights`) 정리.

## 3-1. 정리·보기 다음 단계

- Smart Collection(조건 저장). AI 정리를 의미 검색 벡터로 먼저 묶고 AI에는 이름 짓기만 맡기기(보내는 양 감소).
- 좁은 창: 세로 탭 + 양쪽 패널 + 분할 2개일 때 문서 영역이 일정 폭 아래로 줄면 패널을 자동으로 접기(사용자 결정 대기).
- 두 쪽 보기(spread): 페이지 목록·선택·주석 좌표가 모두 "한 줄 한 쪽"을 전제하므로 위험이 커서 보류. 필요하면 별도 단계로 설계(사용자 결정 대기).
- 참조 미리보기 보강: 저자·연도 인용 정확도, 스캔 PDF(OCR 글자 사용).

## 4. 연구 지능 (v0.6)

- 라이브러리 묻기에 의미 검색 결과도 근거로 쓰기, Zotero·BibTeX 가져오기(보류 중).

## 4-0. For You 다음 단계

- arXiv와 Semantic Scholar의 실제 결과가 쓸 만한지 실사용 확인.
- AI 점수·이유의 품질과 비용 확인.
- 주제로 찾은 논문을 Add할 때 넣을 Collection 고르기(지금은 Unsorted).
- 속도 제한을 완화할 Semantic Scholar API 키 입력.

## 4-1. 동기화 다음 단계

- 변경 기록 정리(오래된 `devices/*.jsonl`을 한 파일로 합치기), 공유 폴더의 쓰이지 않는 PDF·이미지 정리.
- 일부 설정(테마·AI 언어 등)도 옮길지 결정(사용자 결정 대기). iPad 앱은 그다음.

## 4-2. AI 답변 다음 단계

- 실사용 확인: 여러 출판사 PDF에서 그림·표·알고리즘·수식 인식, 기호 힌트가 본문 단어에 잘못 뜨지 않는지, Gloss 속도. 스캔 PDF(글자 없음)는 인식할 수 없어 Region of the PDF로 첨부합니다.
- 그림·표 영역 인식 개선: 캡션(제목) 위에서는 잘 맞지만, 한 단에 그림과 표가 붙어 있거나 글 없는 그림이 이어질 때 본문 쪽 영역이 엇갈릴 수 있음. 쪽을 낮은 해상도로 그려 빈 가로 띠로 그림 경계를 찾는 방법을 검토.
- 코드 저장소(GitHub) 코드 설명은 보류.

- 답이 인용한 쪽·그림의 썸네일 줄(내 PDF에서, 누르면 그 쪽으로). 수식 이미지의 복사(지금은 선택 복사 시 수식이 빠짐)와 매우 넓은 수식의 가로 넘침 처리.

## 5. 남은 v1 세부

- 배포 패키지(macOS dmg, Linux AppImage, Windows 설치본)와 서명: 다른 사람에게 나눠 줄 때. 지금은 `tools/install-local.sh`.
- 앵커를 저장 형식으로도 통합(현재는 읽을 때 구성), Figure 자동 인식, Smart Collection.
