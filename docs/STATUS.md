# 기획서 대비 구현 현황

## 추가·수정 (2026-12-10): 원본의 안전 수정, Show in Finder, 파일과 함께 삭제, 앱 아이콘, 라이선스

**이 묶음은 Qt가 없는 환경에서 작성되어 빌드와 테스트를 한 번도 돌리지 못했습니다.** QML은 qmllint로 문법만 확인했습니다. `cmake --build build --parallel 6`과 `ctest --test-dir build --output-on-failure`가 통과하기 전에는 실사용 데이터로 쓰지 마세요.

원본(x-or-b/Owelk)에서 가져온 안전 수정:

- 주석 포함 PDF 사본이 원본을 비울 수 없음(e1f5485, 82e8d5f): 저장 위치가 원본과 같은 파일이면(경로가 달라도 하드 링크·심볼릭 링크로 같은 파일이면) 거절. 메모리에 먼저 쓰고 한 번에 바꿔 쓰므로 중간에 실패해도 반쪽 파일이 남지 않음.
- 동기화 폴더에서 온 이름이 Owelk 폴더 밖을 건드리지 못함(826cb93).
- 두 번째 실행이 첫 번째가 바쁠 때 같은 데이터로 또 뜨지 않음(815b942): 15초까지 기다렸다가 전달, 그래도 안 되면 종료.
- AI 답변과 노트가 웹에서 그림을 불러오지 않음(562b536): 외부 `<img>`는 대체 글자로 바꿈. Compare Papers 결과 창도 같은 길을 거침(이 포크에서 추가).
- Owelk가 만드는 파일 이름을 Windows도 받음(7e7db99): 사본·다운로드·동기화로 온 논문·내보내기.
- Delete for good이 그사이 복원된 논문·채팅을 지우지 않음(355d066).
- 논문을 완전히 지우면 같은 PDF의 숨은 항목도 함께 지워 다시 추가했을 때 옛 상태가 돌아오지 않음(21f014a).
- 논문을 완전히 지우면 동기화 폴더의 PDF도 정리(cfd8d5f, docs/SYNC.md).

이 포크에서 새로 만든 것:

- Show in Finder(Windows·Linux는 Show in Folder): 폴더만 여는 대신 파일을 선택한 채로 엶. 논문 우클릭 메뉴에 있어 Library·Home·Files 패널·검색에서 모두 쓰임. Word·한글 문서는 Show Original Document로 원래 문서를 보여 줌. Paper Details의 파일 이름 옆에도 버튼(파일이 없으면 Locate…). 탭 메뉴와 Files 패널도 파일을 선택함. 파일이 없으면 폴더를 열고 메시지로 알림.
- Delete Paper and Its File…(여러 편은 Delete Papers and Their Files…): 논문은 Owelk Trash로, PDF는 원래 폴더에서 시스템 휴지통으로. 실행 전에 파일 수와 폴더를 보여 주고 확인받음. 바로 지우지 않고 항상 시스템 휴지통으로 보냄. Word·한글 문서에서 만든 PDF와 그 원래 문서는 건드리지 않음. 기존 Delete Paper·Delete 키·Delete for good·Empty Trash는 그대로. 파일 없이 복원한 논문은 어디서 찾을지 메시지로 알림.
- 앱을 껐을 때 Finder·Dock에서 폴더 모양으로 보이던 문제: 설치 스크립트가 그림이 빠진 `Icon\r`을 복사하던 것이 원인. 스크립트가 그 파일을 건너뛰고 망가진 것은 지우며, 앱도 시작할 때 스스로 고침.
- LICENSE(MIT): 원본의 `Copyright (c) 2026 장태규`를 그대로 두고 그 아래에 `Copyright (c) 2026 김주현` 추가. README에 출처와 라이선스 안내.

테스트(작성만 함, 실행 못 함): fileNamesWorkOnEverySystem, anAppIconWithoutItsPictureIsCleared(macOS), showInFolderSelectsTheFile, aPaperCanBeDeletedWithItsFile, deleteForGoodLeavesARestoredPaperAlone, deletingForGoodStartsThePdfAfresh, syncTakesADeletedPapersPdfOutOfTheFolder, 원본의 테스트들(syncKeepsFileNamesFromTheFolderInPlace 등), tst_workspace의 메뉴 순서.

## 수정 (2026-11-05): 사진 다듬기·누끼, 페이지 속 배경, 제목 줄 더블클릭

- 사진 다듬기: 투명 배경 그림은 그려진 부분만 남기고 빈 가장자리를 잘라 펫이 창 바닥에 바로 섬(원본 x-or-b/Owelk의 keptPicture 방식). 움직이는 GIF는 파일을 그대로 두고 프레임들이 그리는 부분만 보여 줌. 한 번 다듬은 투명 그림을 다시 쓸 때(프로필을 배경으로 등)도 투명 그림으로 알아봄.
- 누끼: macOS 14 이상에서는 배경이 있는 사진(얼굴·프로필)을 Vision으로 사람·동물·물건만 오려 냄. 원래 사진은 함께 보관하고, Pets 창에서 그림 위 ↺ 버튼으로 언제든 원래 사진으로 되돌림. 다른 OS와 macOS 13 이하는 사진 그대로.
- 배경 사진: Home 뒤와 PDF 페이지 주변에 더해 페이지 속(글씨 아래)에도 같은 진하기로 비침. 페이지 위의 그림은 주변과 이어지는 같은 자리. Settings › Appearance › Background picture › Through the pages로 페이지 속만 끌 수 있음. 배경이 없을 때 펫의 첫 프로필 사진이 자동으로 배경이 됨.
- 제목 줄 더블클릭: 창을 화면 크기로 열었거나 크기가 저장돼 있으면 macOS의 확대가 돌아갈 크기를 몰라 아무 일도 없던 문제 수정. 맨 위 제목 줄, 탭 줄의 빈 곳, Home 맨 위 빈 줄을 더블클릭하면 화면을 채우고, 다시 하면 이전 크기(모르면 화면의 80%쯤 가운데)로 돌아옴. 시스템 설정의 “윈도우 제목 막대를 이중 클릭하여” 선택(확대/최소화/아무것도 안 함)을 따름. Windows·Linux는 최대화/복원.
- 테스트: 다듬기 크기, GIF 자르기, 누끼가 없는 환경의 사진, 프로필의 자동 배경, 페이지 속 배경 위치·끄기, 설정 스위치, Home 맨 위 더블클릭. 누끼(Vision)와 macOS 제목 줄 동작은 이 환경에서 빌드할 수 없어 실제 맥에서 확인 필요.

## 추가 단계 (2026-11-05): 사진 펫, 배경 사진

- 사진 펫: 내 사진으로 만든 펫이 고양이 옆에 떠 있음. 순간마다 얼굴을 정함: 평소(대기), 생각 중(답변 작성 중), 말하기, 기쁨, 걱정, 휴식 알림, 졸림, 끌 때, 클릭할 때. 한 순간에 6장까지, 매번 다른 것(Random) 또는 차례로(In turn, 0.6초마다). 움직이는 GIF는 그대로 보관해 계속 움직임. 순간에 얼굴이 없으면 소식은 말하기 얼굴, 그다음 평소 얼굴, 그다음 프로필 사진.
- 펫은 고양이와 사진 펫을 합쳐 최대 3마리까지 함께 나옴. 맨 앞(목록 순서상 첫 번째로 나온) 펫만 말풍선을 띄우고, 나머지는 얼굴(고양이는 동작)로만 반응. 휴식 알림도 그 펫만 셈. 클릭·끌기는 그 펫만 움직이고 더블클릭해야 Owelk가 앞으로 옴.
- Pets 창: 펫 우클릭 메뉴 › Pets… 또는 Settings › Appearance › Desktop pet › Pets…. 펫 켜고 끄기(3마리가 켜져 있으면 네 번째는 비활성), 크기, 새 사진 펫, 이름, 프로필 사진, 순간별 얼굴 추가·삭제(× 또는 우클릭), Random/In turn, 펫 삭제(사진도 지움). 고양이의 Hide 메뉴는 이제 고양이만 끔.
- 사진은 데이터 폴더의 pictures/에 사본으로 보관(스틸은 최대 1200px, 투명 배경이면 PNG, 아니면 JPEG; GIF·WebP 애니메이션은 30MB까지 원본 그대로). 다른 컴퓨터로 동기화되지 않음.
- 배경 사진(Settings › Appearance › Background picture, 또는 Pets 창의 Use as Background): Home 뒤와 PDF 페이지 주변에 깔림(페이지·카드는 그대로, 화면 색은 바꾸지 않음). 진하기 5–100%, 위치(왼쪽/가운데/오른쪽), 투명 배경 그림은 바닥에 서고 높이(40–100%) 조절, 사진은 화면을 채워 잘림.
- 원본 x-or-b/Owelk의 사진 테마 펫 얼굴(1ac9db2 등)과 PictureLayer(8c4b564)를 이 포크 구조에 맞춰 다시 구현. 사진으로 화면 색을 바꾸는 부분은 가져오지 않음(docs/UPSTREAM.md).
- 사진 펫 UI 테스트 6개(보관·최대 3마리·순간별 얼굴·말풍선은 첫 펫만·Pets 창·배경 배치), 설정·메인 창 연동 테스트 추가. 실제 맥에서 끌기·클릭 통과·GIF 움직임은 직접 확인 필요.

## 수정 (2026-10-30): AI 패널 Threads 칸 접기

- AI 패널이 넓을 때 Threads 칸이 늘 옆에 나와 있던 것을 정리: 채팅 목록에서는 보이고, 대화를 열면 자동으로 접혀 대화가 패널 전체 폭을 씀. 헤더 맨 왼쪽 사이드바 버튼으로 언제든 펴고 접으며, 목록과 대화 중의 선택을 따로 기억(ai.threadsOnList, ai.threadsInChat). 칸이 접혀 있을 때는 채팅을 끌어 Thread로 옮기기 대신 메뉴의 이동을 씀. 좁은 패널은 전처럼 한 번에 목록 하나. 접기·펴기와 선택 기억을 확인하는 테스트 추가.

## 수정 (2026-10-28): AI 대화 스크롤, 펫 클릭

- AI 대화: 이전 질문으로 올라가려고 휠·트랙패드나 스크롤 바를 올리면 맨 아래로 끌려 내려가고 바가 튀던 문제 수정. 보이는 대화만 만들고 나머지 높이를 짐작하다 보니 긴 답과 짧은 답이 섞이면 끝으로 갈 때마다 높이가 바뀌어 다시 끝으로 가기를 멈추지 않았음(40턴 대화에서 초당 수천 픽셀씩 계속 움직임). 이제 모든 대화를 만들어 높이가 정확하고, 이미 끝에 있으면 다시 옮기지 않음. 긴·짧은 답이 섞인 대화를 휠로 조금씩 올리고 스크롤 바를 맨 위로 끌어 그대로 머무는지 보는 테스트 추가. 120턴 대화를 여는 데 0.19초(전 0.17초), 200턴 0.28초(검사 환경).
- 데스크톱 펫: 클릭과 끌기로는 고양이만 반응하고 Owelk는 앞으로 오지 않음. 더블클릭해야 Owelk(말풍선이 있으면 그 답변·For You)가 열림. macOS에서는 펫·말풍선·캣타워 창을 Owelk를 활성화하지 않는 패널로 바꿈(클릭만으로 Owelk가 활성 앱이 되며 Owelk 창이 함께 앞으로 오던 원인). 클릭 규칙 테스트 추가. 실제 맥에서 우클릭 메뉴가 Owelk 활성화 없이도 잘 열리고 눌리는지 확인 필요.

## 수정 (2026-10-27): 있지만 동작하지 않던 기능 점검

- For You 톱니바퀴: 탭으로 연 Home에서 For You 톱니바퀴, “For You 설정” 안내 줄, 논문 페이지 열기가 아무 반응이 없던 문제 수정(Home 탭에는 이 신호를 받을 곳이 연결되어 있지 않았음). 이제 시작 화면과 같이 Settings › For You와 페이지가 바로 열리고, 검색칸의 Esc도 동작. Home·Home 탭·Library › For You의 톱니바퀴를 모두 눌러 보는 UI 테스트 추가.
- 새 데이터 폴더: 처음 실행 때 거치는 스키마 14단계의 SQL이 SQLite 3.45(Ubuntu 24.04)·3.51에서 “no such column: w.id”로 실패해 새 데이터 폴더로는 Owelk가 시작되지 않을 수 있었음(3.54는 통과). 바깥 쿼리의 열을 하위 쿼리 ORDER BY에 쓰지 않는 같은 결과의 SQL로 바꿈. 이미 쓰던 데이터는 이 단계를 지나 영향 없음.
- For You 날짜: UTC보다 앞선 지역(한국 오전 9시 전)에서 오늘 날짜 논문을 미래 논문으로 보고 버리고 OpenAlex는 어제까지만 조회하던 문제 수정. 현지 날짜와 UTC 날짜 중 늦은 쪽을 오늘로 봄.
- 백업: Back up now의 폴더 선택 창이 마지막 백업 폴더에서 열림(저장만 되고 쓰이지 않던 backup.folder). 탭을 끌 때 가장자리가 없는 위치에서 나던 경고 제거.
- 점검 방법: 모든 QML 구성요소 인스턴스의 신호·처리기 연결, QML이 부르는 C++ 속성·함수·신호, 화면 사이 함수 호출, 명령 팔레트·단축키, 저장만 되고 읽히지 않는 설정을 대조하고 전체 테스트를 실행. Qt 6.4 검사 환경에서 기존과 같은 실패(아이콘 폰트·PDF 배치 4개, 좁은 AI 패널 1개, Library 휴지통·다중 선택 2개)만 남음. 데스크톱 펫은 Qt 6.5 이상 기능(MultiEffect 등)을 써서 이 환경에서는 확인할 수 없음.

## 추가 단계 (2026-10-23): PDF 인쇄 버튼·단축키

- PDF 상단 프린터 버튼, File › Print PDF, Command Palette의 Print PDF에서 기존 인쇄 기능을 실행. 기본 ⌘P(macOS)/Ctrl+P(Windows·Linux)는 Settings › Shortcuts › Reading에서 변경·해제 가능하며 도움말 시트에도 표시.
- 인쇄 동작 하나를 공유해 분할 화면의 활성 PDF만 단축키에 응답. 집중 읽기에서 도구를 숨겨도 키는 유지하며 쪽·배율·스크롤 위치를 바꾸지 않음. 파일 확인 전, 주석 편집 중, 인쇄 창/작업이 이미 열려 있을 때는 비활성화. 좁은 창에서는 주석 도구를 기존 ⋯ 메뉴로 옮겨 인쇄 버튼 공간 확보.
- 기존 주석 포함 출력·쪽 범위 선택·프린터가 없을 때 PDF 저장 흐름을 재사용. 원본 PDF와 주석 저장 방식은 그대로 유지.
- 빌드 성공. 인쇄 UI 8개, 명령 팔레트 19개, PDF 리더 54개, 주석 포함 실제 PDF 렌더링 검사 3개 통과. 실제 OS 인쇄 창과 물리 프린터 출력은 데스크톱 확인 필요.
- 로컬 테스트 서버·키 저장소 접근을 허용한 전체 ctest는 12묶음 중 10묶음 통과. 기존 macOS offscreen 인쇄 대화상자 타임아웃과 전체 reader_interactions의 WebEngine 초기화 SIGSEGV는 지속됨.


## 추가 단계 (2026-11-24): upstream 11월 17~19일 업데이트

- Reading Guide가 표시마다 모양을 고릅니다(b7cdd67): 글자 위 형광펜, 코멘트, 옆 여백의 짧은 라벨, 그림·표 전체 테두리(Figures에서 찾듯 캡션으로 찾음). Settings › AI › Reading guide에서 Detailed(쪽마다 1개쯤, 8~30개, 설명 자세히, 기본)와 Concise(3쪽에 1개쯤, 5~12개, 한 문장)를 고릅니다. 이 포크의 정돈된 가이드 글(제목·글머리표)과 표시 카드 모양은 그대로 두고 종류 아이콘·그림 이름만 더했습니다. 이 일을 위해 upstream의 그림·표 찾기(ReferenceFinder::figures)를 함께 옮겼습니다.
- 채팅마다 쓰다 만 질문과 읽던 위치를 기억합니다(f9c1d66). 채팅 탭·Threads·PDF 탭을 오가도 질문창 글이 섞이거나 맨 끝으로 튀지 않습니다. 한글을 조합하는 중에 채팅을 바꿔도 마지막 글자가 그 채팅에 남습니다(82971a8).
- 논문에서 Ask AI를 하면 여러 채팅 중 마지막으로 쓴 채팅으로 갑니다(a4ede36). 채팅 탭을 눌러도 Document 패널의 Symbols는 마지막 PDF의 것을 유지합니다(2befd44). 채팅을 노트로 저장 아이콘이 내보내기 모양(873790a).
- 동기화 버그(b4a29de의 동기화 부분만): 동기화를 켜면 "있으면 고치고 없으면 넣는" 저장이 조용히 실패했습니다. 이 포크에서는 For You 주제·팔로우 인물·상태 저장과 논문 다시 연결 때 읽던 위치가 해당합니다(테스트로 실패 재현 후 수정 확인). 동기화가 켜진 채 Owelk를 열면 예전 트리거를 새로 만듭니다. upstream의 읽은 시간 부분은 이 포크에 그 기능이 없어 뺐습니다.
- 검증: AiTest 28, AnnotationTest 13(모든 종류의 AI 표시 포함), store_and_pdf 70(동기화 수정 테스트 포함), tst_aitab 11(채팅별 질문 기억), PDF 리더 57, 나머지 ctest 통과(picture_pets_ui 기존 실패 그대로). 실제 화면·AI 답은 확인하지 못했습니다.

## 추가 단계 (2026-11-17): Reading Guide 표시가 논문에 붙도록, 읽기 좋게, 패널 좌우 이동

- 고침: Reading Guide의 표시 카드에서 Add to Paper를 눌러도 PDF에 안 보이던 문제. 표시는 저장됐지만 upstream 코드가 "형광펜 바뀜" 신호만 보내고, 이 포크의 리더는 논문별 신호(readerHighlightsChanged)를 받아야 다시 그리기 때문이었습니다. AI 표시 추가·한꺼번에 지우기가 이제 그 논문의 리더에 바로 그려집니다.
- 읽기 좋게: 가이드를 "무엇에 관한 논문인지 / 먼저 알아둘 것 / 읽는 순서(꼼꼼히·훑기)" 제목과 짧은 글머리표, 굵은 핵심어로 쓰도록 요청을 바꿨습니다(upstream은 짧은 문단 몇 개). 노트 제안 카드는 마크다운을 지운 회색 4줄 대신 노트 모양 그대로(제목·목록·굵게) 보여 주고 Show all로 펼칩니다. 표시 카드는 종류·쪽을 색 글씨로, 인용은 따옴표 속 기울임으로, 설명은 잘리지 않게 보여 줍니다.
- 패널 좌우: AI 채팅 패널과 Threads 패널을 제목 우클릭(Move … to the Left/Right)이나 View 메뉴(AI Chat on the Left, Threads on the Right)로 반대쪽에 둘 수 있습니다. 세션에 저장됩니다.
- 검증: AnnotationTest AI 표시 2개(리더 다시 그리기 신호 포함), AiTest 28, tst_aitab 10(표시 카드 글, 노트 카드 마크다운, 패널 이동 메뉴), tst_threads 5, PDF 리더 57. 실제 화면과 실제 AI 답은 확인하지 못했습니다.

## 추가 단계 (2026-11-17): upstream 11월 13~16일 업데이트 (Reading Guide 외)

- 링크 주소 표시(6e9c710, bfd14b4, 2d606ee): 링크(AI 답·노트·웹 페이지) 위에 마우스를 올리면 그 주소가 상태 표시줄에 보입니다(Owelk 안의 링크는 "Paper · 제목 · p. 3"처럼). 상태 표시줄이 없는 집중 모드에서는 왼쪽 아래에 뜹니다.
- Copy Citation(5c82a6b, f90fe77): 논문 메뉴와 Library 여러 편 선택 메뉴에서 IEEE·APA 참고문헌을 클립보드로 복사합니다(doi.org에서 저널·학회 정보를 가져옴).
- 채팅에 붙인 논문(a70e02a, 843a2db, 8722852, bed543e): 붙인 논문은 AI가 한 번에 읽을 수 있는 동안 통째로 보내고 넘치면 검색해 보냅니다. 너무 길다고 거절하면 검색으로 다시 묻습니다. 다른 곳의 PDF를 채팅에 붙이면 Library에 섞이지 않는 "채팅 첨부"로 남고, 직접 열거나 Add to Library 하면 논문이 됩니다(스키마 24: documents.chat_only).
- 그 밖: 자동 백업이 바뀌지 않은 파일을 앞 백업과 공유(7588e94), 거의 빈 검색 색인을 작게 다시 씀(8bb9e4d, 2d65441), 읽던 위치가 그대로면 동기화 기록을 늘리지 않음(390dfce), 웹 탭 캐시 100MB 상한(cf0b19c), Mac SDK가 바뀌어도 빌드되게(e6e8580), Syncthing 안내(2bfd419).
- 가져오지 않은 것: For You 동기화 조정(5c1525f, 8e1fd0a)과 디스크 복제 공유(1b4b1c8, 6c00c7e)는 이 포크의 For You·동기화 구조와 달라서, 채팅 첨부 동기화·정리(46de7cd, 3796110, 4b68b1b, f901509)는 upstream의 새 동기화 엔진과 단어장(Words)이 필요해서, iPad 전용 커밋은 데스크톱과 무관해서 뺐습니다. 11월 12일의 테마 갤러리·설정 재구성은 이전에 정한 대로 가져오지 않았습니다.
- 검증: store_and_pdf 69, ai_providers 28, AnnotationTest 12(인쇄 대화상자 테스트 제외: 이 환경에서 멈춤), PDF 리더 57, 그 밖의 ctest 통과(picture_pets_ui의 기존 실패 2개는 그대로). 실제 화면은 확인하지 못했습니다.

## 추가 단계 (2026-11-17): Reading Guide를 upstream 그대로 (from x-or-b's 4883602, af3c064, cde0687)

- 주인장이 11월 16일 올린 Reading Guide로 이 포크의 Paper Guide를 바꿨습니다. 논문 개요와 읽는 순서(꼼꼼히 읽을 곳·훑을 곳)를 쓰고, 핵심 구절(주장·용어·방법·결과)에 표시와 짧은 설명을 제안하며, 큰 그림은 노트 제안 카드로 줍니다. 답 아래 표시 카드에서 고른 것만 Add로 형광펜+코멘트로 한 번에 추가되고, 한 번의 실행 취소나 Remove로 함께 빠집니다. 인용이 그 쪽(또는 앞뒤 쪽)에서 한 번만 찾아질 때만 붙고, 이미 표시된 곳은 덮지 않습니다.
- Annotations 목록은 AI 표시에 꼬리표를 달고 내 것/AI 것만 걸러 볼 수 있고, 표시 우클릭 Ask AI about This는 그 가이드의 채팅으로 돌아갑니다. 코멘트 위에 마우스를 올리면 카드가 뜨고 수식이 있으면 그려집니다.
- 여는 곳: 논문 채팅을 새로 열면 Reading Guide 버튼, AI 메뉴 Reading Guide with AI(⇧⌘G), 명령 팔레트 "/reading guide", 리더 More 메뉴·페이지 우클릭.
- 저장소: 스키마 23(highlights.ai_origin, 어떤 답에서 온 표시인지). 여러 표시를 한 단계로 되돌리는 실행 취소(HistoryStep.more)도 upstream에서.
- 이 포크의 예전 Paper Guide 프롬프트(다섯 섹션)는 지웠습니다.
- 검증: AnnotationTest의 AI 표시 테스트 2개 포함 5개, AiTest 27개(readingEachPaperInFull은 한 번 실패 후 단독 4회 통과, 순서 의존 가능성), store_and_pdf 66, tst_aitab 9(가이드 버튼, 표시 카드), PDF 리더 57. 실제 AI 답과 화면은 확인하지 못했습니다.

## 추가 단계 (2026-11-16): 다 읽은 논문 세 줄 정리 (from x-or-b's 17a0254)

- 논문 하나를 읽음으로 표시하면(Mark Paper as Read 등) 위쪽에 "Marked as read. Keep three lines about it?" 알림이 뜹니다. Write Note는 "제목 · Summary" 노트(논문 링크, Key idea / Method / Limits 빈 줄)를 논문 옆에 열고, Draft with AI는 같은 노트를 열고 AI가 논문 전체를 읽고 세 줄을 채워 넣습니다(그 대화 링크 포함). 여러 편을 한꺼번에 읽음으로 바꾸면 묻지 않고, 12초 뒤 사라집니다.
- 주인장 Owelk에 "가이드" 기능은 따로 없고(이 포크의 Paper Guide는 10월 16일 이 포크에서 만든 것), 가장 최근의 읽기 도우미가 이것입니다. 데스크톱 펫이 같은 제안을 하는 부분은 이 포크의 펫과 달라 가져오지 않았습니다.
- 검증: tst_aitabs_workspace에 읽음 신호·세 줄 노트 테스트 추가(6개 통과), 앱 시작 확인. AI 초안 채우기는 실제 AI로 확인하지 못했습니다.

## 추가 단계 (2026-11-16): For You에서 바로 읽기

- For You 논문 줄(Home과 Library › For You)에 Open in Reader 버튼이 늘 보이고, 줄을 두 번 클릭해도 같습니다: Add처럼 Library에 넣은 뒤 그 논문이 바로 열립니다. 하나만 추가하면(Add, 미리보기의 Add 포함) 끝나는 대로 열리고, 여러 개를 한꺼번에 추가하면 열지 않습니다. 무료 PDF가 없으면 논문 페이지가 열립니다.
- 우클릭 메뉴: Open in Reader, Open in New Tab(새 탭에서 열기), Preview, Add to Library, Open Page, Dismiss(Home은 Show in For You 포함).
- 검증: ForYouTest에 가짜 서버로 "열기→추가 후 새 탭으로 열림, 여럿은 열지 않음" 테스트 추가(7개 통과), 두 화면의 메뉴·함수 로드 확인. Main을 띄우는 tst_library는 이 환경에서 돌지 않아 실제 클릭으로는 확인하지 못했습니다.

## 추가 단계 (2026-11-16): 채팅 탭을 AI 패널로 되돌리기 (이 포크에만)

- 탭으로 꺼낸 AI 채팅을 AI 패널 위로 끌면 "Drop to open the chat here" 표시가 뜨고, 놓으면 패널에서 그 채팅이 열리고 탭은 닫힙니다. 채팅 탭만 받고(논문 탭은 아님), 보이는 AI 패널만 받습니다(채팅 탭 안의 화면은 받지 않음). upstream에는 없는 기능입니다.
- 검증: tst_aitabback 4개(ctest ai_chat_tab_back_ui). 같이 CMake에서 빠져 있던 ai_chat_tab_ui, ai_chat_tabs_workspace_ui, ai_threads_ui를 다시 등록했습니다(모두 통과). 실제 마우스 끌기는 확인하지 못했습니다.

## 추가 단계 (2026-11-16): AI를 upstream(x-or-b) 그대로 (upstream/main 2d606ee)

- 답을 만드는 C++(src/ai: AiService, AiProviders, AiContext, ChatGptAccount, Keychain)과 AI 화면(AiController, AiPanel, AiRuns, AiTab, ThreadsPanel, AiNotice, AiNames)을 upstream 것으로 바꿨습니다. 그래서 upstream처럼: 대기 질문과 Send now, 질문 다시 묻기·고치기·갈래 만들기, 첫 답으로 채팅 이름 짓기, 다음 질문 제안, 노트 제안 카드, 여러 논문 개요와 "논문마다 끝까지 읽기", 웹 검색, ChatGPT로 로그인(Settings › AI), 표 위를 끌 때 글자 굵어짐 고침, 패널과 탭이 같은 답을 함께 보여 줌(AiRuns), 채팅을 분할 칸으로 끌어다 놓기, 채팅 탭이 옆 논문을 따라감.
- Threads는 upstream처럼 따로 여는 패널(View › Threads, ⇧⌘J)이고, 채팅을 담는 폴더입니다(논문마다 자기 폴더, 직접 만든 Thread, 수동 정렬).
- 이 포크 것은 남김: 한국어 검색 번역(translateSearch), Paper Guide, Gloss 팝업(glossCacheKey), 답변 글꼴·양쪽 맞춤, 탭마다 패널 기억, 논문 이름 표시(P-표시와 읽은 논문 이름은 제목만).
- 저장소: 스키마 21·22 추가. 이 포크의 Thread(ai_topics)는 같은 ID·이름의 폴더로, 논문 Thread에 넣은 채팅은 그 논문 폴더로, 논문을 따르던 채팅은 그 논문 폴더로, General은 폴더 없음으로 옮깁니다. 채팅·메시지는 그대로이고 ai_topics와 topic_id는 지우지 않습니다. 21 전에 백업을 만듭니다. 동기화 표도 ai_topics → ai_folders.
- 아이콘 글꼴에 threads, sort 두 글자 추가(upstream의 lucide.ttf에서).
- 가져오지 않은 것: Gloss의 단어장(saveWord), 상태 표시줄의 링크 주소 표시(LinkReporter는 넣었으나 표시는 없음), iPad 전용 부분, 한글 표기 번역, upstream의 설정 재구성.
- 검증: store_and_pdf 66, ai_providers 28(upstream 테스트 + 이 포크의 gloss·guide), tst_threads 4(새로 씀: 폴더 이동, 수동 정렬), tst_aitab 7, tst_aitabs_workspace 5, tst_tree 19, tst_pet 46. 이 환경에서 Main 전체를 띄우는 tst_ai는 WebEngine 때문에 돌지 않아 upstream의 tst_ai는 가져오지 않았습니다. 실제 화면은 확인하지 못했습니다.

## 추가 단계 (2026-11-12): 답변 글꼴·양쪽 맞춤 (워드처럼 고르기)

- Settings › AI › Answer text에 Typeface(이 컴퓨터의 모든 글꼴, 목록에서 첫 글자를 치면 이동; 기본 System), Justify(양쪽 맞춤)를 추가하고 글자 크기 범위를 앱 글자 -3 ~ +12로 넓혔습니다. 답변·질문 말풍선·미리보기에 적용됩니다. Times New Roman처럼 한글이 없는 글꼴은 한글만 시스템 글꼴로 그려집니다.
- 검증: tst_aitab 7개(글꼴·맞춤·크기 포함). 실제 화면에서의 모양은 확인하지 못했습니다.

## 추가 단계 (2026-11-12): AI 패널이 탭을 따라감

- 탭마다 AI 패널을 어떻게 두었는지 기억합니다: 패널을 열어 둔 탭으로 돌아오면 그때의 채팅과 함께 다시 열리고, 닫아 둔 탭에서는 닫힌 채로 있습니다. 처음 보는 탭은 지금 상태를 그대로 둡니다. 답이 오는 중이면 채팅을 바꾸지 않습니다. Settings › AI › Panel follows the tab(기본 켜짐)으로 끕니다. Owelk가 켜져 있는 동안만 기억합니다.
- 검증: 기억 규칙(AiPanelMemory) 테스트 1개를 tst_aitab에 추가(6개 통과), 앱 시작 스모크. Main에 연결한 부분은 이 환경에서 작업공간 테스트가 실행되지 않아 실제 탭 전환으로는 확인하지 못했습니다.

## 추가 단계 (2026-11-12): 읽기 좋은 AI 답변 (from x-or-b's 07ddd9e)

- 답변 글자 크기(앱 글자 + 2가 기본), 줄 간격과 그에 맞는 문단·제목 간격(Compact/Comfortable/Relaxed), 넓은 채팅 탭에서 가운데 정렬된 읽기 폭(답변 글자 48자 분량), 시스템 글자 렌더링. Settings › AI › Answer text에서 조절하고 미리보기가 바로 바뀝니다.
- Markdown 본문이 화면이 준 글자 크기를 따릅니다(Qt가 <body>에 앱 글꼴을 써넣어 font.pixelSize를 이기던 문제).
- 분할 화면의 칸 최소 폭은 앞에 있는 탭에 따라 다릅니다: 채팅 320, 논문 360(확대·쪽·도구가 겹치지 않는 폭, 340까지 재 봄), Home·Library·노트·웹은 440. 그래서 논문 옆 채팅을 전보다 80 더 넓힐 수 있습니다(이전에는 모든 칸이 440).
- 가져오지 않은 부분: upstream의 "Back to the question" 고침, 외부 그림 주소 제거, 한글 표기 번역.
- 검증: tst_aitab 5개, tst_tree 19개, tst_aitabs_workspace 5개, PDF 리더 57개(360 폭 도구 막대 포함), store_and_pdf, ai_providers 통과. tst_threads의 test_9a, tst_settings의 test_chatGptAccountIsAskedForAtStart는 이전부터 실패. 실제 화면에서의 모양은 확인하지 못했습니다.

## 추가 단계 (2026-11-12): AI 채팅을 탭으로 (from x-or-b's a7ffbd0, 5828fca)

- 열어 둔 채팅의 제목 옆 ↗ 버튼(Open in New Tab) 또는 채팅 목록 메뉴의 "Open in New Tab"으로 그 채팅이 문서 영역의 탭이 됩니다. 한 채팅은 탭 하나(다시 열면 있던 탭으로 이동)이고, 탭이 생기면 AI 패널은 닫힙니다. 분할 화면에 논문 옆으로 둘 수 있고 세션을 다시 열면 돌아옵니다.
- 탭은 채팅의 제목을 따라가고(이름 바꾸기), 채팅이 휴지통에서 완전히 지워지면 닫힙니다. 탭 안에는 Threads 열·뒤로가기·New chat이 없습니다(그 채팅에 묶임).
- 이전에 만들었던 별도 창 방식은 지웠습니다(upstream이 쓰는 탭 방식으로 바꿈).
- 한계: upstream의 AiRuns(답을 한곳에서 관리해 패널과 탭이 같은 답을 실시간으로 보여 줌), 대기 질문(74f317d), Send now(c34a2fa), 분할로 끌어다 놓기(eb91d1d), "옆 논문 따라가기"(e266557)는 아직 가져오지 않았습니다. 이 포크의 AI 패널이 upstream과 많이 달라 AiRuns를 먼저 가져와야 합니다.
- 검증: tst_aitab 4개, tst_aitabs_workspace 5개(ctest ai_chat_tab_ui, ai_chat_tabs_workspace_ui), tst_tree 18개. tst_threads의 test_9, test_9a는 이 변경 전부터 실패. 실제 앱 화면은 확인하지 못했습니다.

## 추가 단계 (2026-11-05): 그림 펫용 사진 검색

- Pets 창에서 그림 펫을 고르면 "Find pictures"가 나옵니다. 이름·주제로 검색(Wikimedia Commons 사진은 키 없이, GIF·밈은 본인의 무료 Giphy 키로)해 고른 사진(또는 앞 10장)을 프로필·각 순간의 얼굴로 한 번에 추가합니다. 자르기·누끼는 기존 그림 펫 처리가 합니다. 라이선스·작성자는 사진에 올리면 보이고, 추가한 것만 이 컴퓨터에 보관합니다.
- 검증: 가짜 서비스 서버로 C++ 테스트 6개(picture_search), tst_petpictures에 분배 테스트. 이 파일의 test_theBackgroundPictureStandsOrFills, test_thePetsWindowTurnsPetsOnAndMakesOne은 변경 전부터 실패. 실제 Commons·Giphy 서버와 화면은 확인하지 못했습니다.

## 추가 단계 (2026-11-05): 설정 창 이동

- 설정 창(⌘,)의 왼쪽 목록이나 위쪽 띠를 마우스로 끌면 창이 따라 움직입니다(메인 창 안에 머물고, 다시 열면 가운데). 검증: tst_settings에 끌기 테스트 추가. 같은 파일의 test_chatGptAccountIsAskedForAtStart는 이 변경 전부터 실패.

## 추가 단계 (2026-11-04): Word·한글 문서 열기, Save / Save a Copy

- .docx·.doc·.dotx·.odt·.rtf·.hwp·.hwpx를 창이나 Library에 끌어다 놓거나 File › Open…, Finder의 Open With로 열면 LibreOffice(있을 때)가 백그라운드에서 PDF로 바꾸고 그 PDF가 Library에 들어가 탭으로 열림. 원본 문서는 건드리지 않고, 같은 파일(경로·크기·수정 시각)은 한 번만 변환해 데이터 폴더의 converted에 보관. LibreOffice가 없으면 설치 안내를 띄움(앱에 포함하지 않음). 변환은 Owelk 전용 프로필로 해서 열려 있는 LibreOffice와 부딪히지 않고 3분 제한.
- File › Save(⌘S)는 주석이 든 PDF를 원본 옆에 "이름 (annotated).pdf"로 바로 만들고(있으면 2, 3…), Save a Copy…(⇧⌘S)는 위치를 고름. 변환한 문서는 원본 문서 옆에 만들어짐. 원본 PDF·문서는 덮어쓰지 않음. docx·hwp로 되돌려 저장하지는 않음(서식이 깨짐).
- 검증: 가짜 soffice로 변환·캐시·실패·LibreOffice 없음 C++ 테스트 5개, PDF 리더 55개, 끌어놓기 분류 통과. 실제 LibreOffice로 docx·hwp 변환과 모양은 이 컴퓨터에 LibreOffice가 없어 확인하지 못함.
- 탭 줄의 빈 곳을 두 번 클릭하면 창이 확대/복원됩니다(탭·그룹 라벨 위는 제외, 브라우저와 같음). 검증: 확대 동작은 tst_workspace에 추가했으나 이 환경에서는 WebEngine 초기화 단계의 기존 크래시로 작업공간 테스트 파일이 실행되지 않아 실제 실행은 못 했습니다.

## 추가 단계 (2026-10-19): 데스크톱 펫 알맹이 (Allmeng-E)

- Settings › Appearance › Desktop pet에서 켜면(기본 꺼짐) 턱시도 고양이 알맹이가 다른 앱 위에 떠 있음. 크기(Small/Medium/Large), 캣타워(Always shown/Only while it sleeps), 휴식 알림 간격(Off/25/50/90분) 설정. Wayland에서는 창 위치를 정할 수 없어 숨김.
- 그림과 움직임은 [docs/pet/tuxedo-cat-pet.html](pet/tuxedo-cat-pet.html)이 기준: POSES(sit·groom·knead·walk·run·sleep·sleepBack·belly·stretch·arch)와 head()/leg()/leg2()를 QML Shape + PathSvg로 옮김(WebEngine 미사용). 서 있는 자세(stand)는 걸음 없는 walk. 포즈별 화면은 [screenshots/poses-light.png](pet/screenshots/poses-light.png), 낮잠에 드는 과정은 [screenshots/nap-sequence.png](pet/screenshots/nap-sequence.png).
- 혼자 하는 행동은 HTML의 next() 표 비율: 앉기(20~60초)·그루밍·걷기·캣타워에서 5~20분 낮잠(옆으로 눕기와 등 돌리고 자기 반반, Zzz 표시)·배 보이며 뒹굴기·기지개+야옹·우다다(한 시간에 한두 번, 10분 안에 두 번은 없음). 사용자가 놓아 둔 높이의 가로선 위를 걷고, 끄는 동안·화면 잠금·Owelk 숨김(macOS) 중에는 멈춤.
- 천천히, 고양이답게: 행동마다 템포가 정해짐(22% 느릿느릿 ×2.1, 보통 ×1.25, 가끔 활기 ×0.9). 산책은 몸길이의 절반/초(느릿하면 1/4), 우다다는 몸길이의 3.4배/초로 달려 한 걸음(0.27초)에 몸길이 정도 나아가므로 다리 움직임이 보임(화면 가로지르는 데 몇 초).
- 부드럽게: 포즈가 바뀔 때 새 포즈가 옛 포즈 위로 서서히 나타남(눕기는 길게, 벌떡은 짧게), 걷기·우다다는 가속·감속, 다리는 실제 간 거리만큼만 걸음(발이 미끄러지지 않고 멈추면 곧게 섬), 엎드림·점프·달리기가 서로 이어짐, 방향을 바꿀 때 몸이 좁아졌다 넓어지며 돌아섬, 눈 깜빡임·착지·말풍선·캣타워 등장이 부드러움. 창은 정수 점으로만 움직이므로 고양이는 그 안에서 소수 점까지 움직임.
- 클릭하면 벌떡 일어나(귀 쫑긋, 짧게 뜀) 하던 것과 다른 행동을 함(꾹꾹이 중에는 놀라기만, 우다다 중에는 무시). 클릭·끌기로는 Owelk가 앞으로 오지 않고, 더블클릭해야 Owelk가 앞으로 옴(말풍선이 떠 있으면 고양이나 말풍선을 더블클릭해 그 말풍선의 동작). 우클릭 메뉴: Open Owelk, Move the tower here, Hide Allmeng-E.
- 캣타워는 자기 창이라 어디로든 끌어 옮길 수 있고(위치는 기억됨, 처음엔 고양이 옆), 고양이는 낮잠 때 선 위에서 타워 쪽으로 걸어가 웅크렸다 뛰어올라 잠. 타워가 선보다 높이 있어도 뛰어오르고, 자는 동안 타워를 옮기면 함께 감. 깨어 내려올 때는 타워 옆 바닥에 내려앉음. 타워 설정이 Only while it sleeps이면 낮잠 때만 나타나 천천히 사라짐. 고양이를 끌어 옮기면 타워에서 내려온 것으로 봄.
- 캣타워 종류: 1단·2단·3단(아래 단이 더 넓음)·해먹. Settings › Appearance › Tower size 또는 타워 우클릭 메뉴에서 바꾸며, 위에 있던 고양이는 새 타워로 옮겨 감. 해먹에서는 천 속에 눕듯이 가라앉아 잠. 타워 위에서 가끔 앉아 사용자를 바라보며(눈동자가 포인터를 따라감) 시간을 보냄.
- 왼쪽을 볼 때는 경로를 뒤집어 그리지 않고, 그린 그림을 한 장으로 좌우 반전함(GPU의 곡선 렌더러가 뒤집힌 경로를 잘못 그려 꼬리가 잘리고 끊기던 문제).
- 우다다: 0.85초 엎드려 씰룩 → 가속 → 한 걸음 0.27초 네 단계 걸음으로 화면 반대편 밖까지 → 30초~2분 뒤 반대쪽에서 걸어 들어옴. 엎드릴 때부터 돌아올 때까지 말풍선 없음, 그 사이 알림은 버림.
- Owelk 반응: AI 답변 쓰는 중 꾹꾹이, 완료 깡충+말풍선, 실패 놀람+말풍선, For You 새 논문 귀 쫑긋+말풍선, 휴식 알림 기지개+말풍선(문구는 HTML 그대로).
- 조용히: 앉아 있을 때는 꼬리 한 번·깜빡임을 25~60초에 한 번, 잘 때는 초당 30번 숨쉬기만 다시 그림(등 돌리고 잘 때의 귀 파르르·꼬리 끝 까딱도 수십 초에 한 번). 클릭은 투명한 부분을 통과하고(포즈·방향이 바뀔 때 영역 재계산) macOS에서는 마우스 이동마다 판단. 창에는 사방에 여백이 있어 어떤 포즈도 가장자리에서 잘리지 않음(테스트로 확인).
- 원본 x-or-b/Owelk의 8c4b564·aeb7218·777fc77에서 펫 창·서비스·설정만 가져옴(집중 모드·그림 테마·앱 아이콘은 제외). `OWELK_PET_PACE`(배속)·`OWELK_PET_FIRST`(첫 행동) 환경 변수와 tools/pet_cpu.sh로 직접 지켜보거나 CPU를 잴 수 있음.

## 추가 단계 (2026-10-18): 연구자·기관 팔로우

- Settings › For You › Researchers and institutions에서 Researcher/Institution을 선택해 OpenAlex 검색 → 소속·국가·도시·논문 수를 확인 → Follow. 펼치기에는 제공된 기관 홈페이지, ORCID(연구자), OpenAlex 프로필·Paper List와 홈페이지/Scholar 검색을 표시. 연구자 홈페이지를 이름으로 추측해 직접 링크하지 않음. 기존 People · Semantic Scholar의 팔로우·검색·대기 후 재시도는 유지.
- 한글 연구자 이름은 기존 로컬 영문 후보를 사용하고, 한 번의 검색으로 최대 25개 기록을 받아 이름 유사도 순 상위 5개를 표시. 기관은 원래 이름으로 검색할 수 있고 설정된 AI가 준비한 번역 후보를 눌러 재검색할 수 있음. 후보만으로 동명이인을 확정하지 않음. 번역이 뒤늦게 와도 API 검색을 자동 재시작하지 않음.
- 같은 조회는 세션 내 10분 캐시, 진행 중 중복 요청 방지, 오래된 응답 무시. HTTP 429의 Retry-After를 기다리고 웹 링크는 계속 사용 가능. 선택적인 OpenAlex 키는 기존 Keychain 저장소에 보관하며 DB/동기화에 포함하지 않음.
- 팔로우한 연구자와 기관(하위 기관 포함)의 최근 article/preprint를 For You의 Check Now/기존 하루 한 번 검사로 수집. 기간·출처별 편수 제한을 지키고, DOI/arXiv/OpenAlex ID로 카드 중복을 제거. 한 논문이 여러 팔로우에 해당하면 카드 한 장을 유지하면서 각 출처 필터에 포함. 공개 PDF가 있으면 기존 Preview/Add 흐름 사용.
- 스키마 20의 별도 foryou_entities 표를 추가해 이 포크의 스키마 19 Semantic Scholar ID와 충돌하지 않게 함. 팔로우·해제·프로필은 라이브러리 동기화 대상. 원본 x-or-b/Owelk의 OpenAlex 작품 파서·기간 필터를 현재 구조에 맞춰 반영.
- 실제 공개 OpenAlex API로 연구자/기관 검색과 기관별 최근 논문 필터 HTTP 200 확인. 독립 C++ 팔로우 테스트 6개, OpenAlex UI 5개, 기존 People UI 10개, 원문 이동/읽기 보조 UI 8개 통과. 전체 빌드 성공. 전체 ctest 11묶음 중 9묶음 통과; 기존 macOS offscreen 인쇄 테스트 타임아웃과 전체 리더 WebEngine 초기화 SIGSEGV는 지속됨. 임시 데이터로 실제 앱 offscreen smoke도 같은 WebEngine 초기화 지점에서 종료되어 실제 데스크톱 창 동작은 수동 확인 필요.


## 추가 단계 (2026-10-18): 전체 화면 집중 읽기

- F8 읽기 모드를 전체 화면으로 확장. 기본 단축키일 때 ⌘/Ctrl+Shift+F도 지원. 패널·탭·PDF 도구·상태 표시줄을 숨기고, 위쪽 가장자리에 포인터를 올리면 탭 전환·검색·뒤로/앞으로·패널 열기·Exit Focus가 나타남. 상단 바는 PDF 위에 겹쳐 나타나므로 페이지 크기와 좌표를 바꾸지 않음.
- 원래 패널 설정을 바꾸지 않고, 종료 시 일반/최대화 창 상태 복원. 집중 모드 중 자동 저장하거나 앱을 닫아도 원래 창 크기를 저장. 이미 전체 화면이었다면 그대로 유지. Home으로 가거나 패널을 열면 집중 모드 종료. Settings › Appearance › Reading Focus에서 전체 화면 전환만 끌 수 있음.
- 검증: 전체 빌드 성공, 독립 offscreen 집중 모드 테스트 8개 통과(창 상태 복원, 네이티브 종료, 상단 자동 숨김·탭 전환·종료 포함). 실제 macOS 전체 화면 애니메이션·노치와 Windows 창 전환은 데스크톱 확인 필요.

2026-10-10 기준. 현재는 **PDF 리더 + 웹 탭 + 라이브러리 + 주석·노트와 연결 + 단어·의미 검색 + 탭 그룹 + AI 읽기 보조 + 백업·내보내기 + 폴더 동기화**를 갖춘 Research Workspace입니다. 기획서 v0.1–v0.5와 v1 마무리 항목을 구현했습니다. macOS에서 빌드·자동 검증했고, Linux·Windows는 GitHub Actions CI로 빌드·테스트합니다(실기기 확인은 남음).

핵심 원칙은 **가볍고 빠름**입니다. 시작할 때 라이브러리를 훑지 않고, 무거운 작업(본문 색인·OCR·의미 벡터·백업)은 낮은 우선순위 배경 스레드에서 읽는 동안 멈추며, 선택 기능(의미 검색·OCR·주석 PDF)은 켜거나 설치하기 전에는 아무 비용이 없습니다.

| 기획서 | 현재 구현 | 남은 범위 |
| --- | --- | --- |
| 1–3. 개요·원칙 | 로컬 저장, 원본 PDF 불변, 출처 검증(SHA-256·파일 스탬프 캐시), 외부 전송은 웹 탭·명시적 조회·동의한 AI·의미 검색 엔진 요청만 | 실제 대형 PDF 성능 실측 |
| 4. 객체 모델 | 공통 Document ID(PDF·웹, 탭에도 저장), 공통 DocumentAnchor(위치·문장 인용, 하나의 이동 경로) | 앵커 저장 형식 통합(현재는 읽을 때 구성) |
| 5–6. 실행·Home | 세션 복원, 비정상 종료 감지·안내·편집 초안 복구, Home 검색·웹 검색·이어 읽기 카드·For You·Collections·최근 논문·노트·AI 대화(마지막으로 연 순서) | — |
| 7–10. 문서·웹·탭 | PDF·암호 PDF·분할·탭 단축키, 웹 탭(진행 막대·프레임 PDF 안내), 이름 있는 탭 그룹(접기·Collection 저장), AI 탭 정리(승인 후 적용) | Reader Mode, 웹 탭 상태 유지, OS 창 분리 |
| 11. 정리 | 라이브러리(Papers·Notes·Trash, Collection·Tag·읽기 상태·중복·색인 제외), 논문·노트·AI 대화를 함께 담는 휴지통, 관련 논문·노트 | Smart Collection |
| 12–16. 검색·커맨드 | FTS5 본문(+OCR), 단어 순서 무관·점수 순위, 범위 칩·검색어 조건, 선택적 의미 검색(Ollama·OpenAI), 명령 팔레트 | — |
<<<<<<< ours
| 17–21. 주석·연결 | 5색 주석·코멘트, 영역 표시(캡션 함께), 노트 링크·역링크, 주석 포함 PDF 내보내기(표준 주석). 이전 Captures는 주석·노트로 통합(스키마 15) | Figure 자동 인식 |
| 22–27. 노트·AI | Markdown 노트, AI 4종(Claude API, OpenAI API, ChatGPT 계정, Ollama), 모델·추론 강도·Fast, 이미지·PDF/웹 영역 첨부(저장 안 함), Thread(논문별 자동 + 여러 논문을 묶는 나만의 Thread)와 그 안의 Chat, 채팅에 여러 논문(3편까지 전문, 그 이상은 구절 검색)·Collection·라이브러리 전체 첨부, 선호 언어, 논문 비교표, 쪽별 번역·논문 요약, 탭·Collection AI 정리 | 라이브러리 전체에 묻기(v0.6) |
| 28–32. 데이터·기술 | C++20 + Qt Quick/PDF/WebEngine, 공유 폴더를 통한 컴퓨터 간 동기화(Google Drive·Dropbox·Syncthing, 항목별 나중 변경 우선), SQLite(라이브러리 스키마 19, 색인 4, 업그레이드 전 백업), 백업·복원, Markdown·BibTeX 내보내기, 단축키 변경, macOS·Linux·Windows 키 저장소, 로컬 설치 스크립트, 자동 테스트 7묶음 | Linux/Windows 실기기, 배포 패키지 |
=======
| 17–21. 주석·연결 | 5색 주석·코멘트, 영역 표시(캡션 함께), AI 읽기 가이드의 표시(제안 카드에서 골라 추가, 한 번에 실행 취소, AI 표시 구분·필터, 표시에서 그 대화로 묻기), 노트 링크·역링크, 주석 포함 PDF 내보내기(표준 주석). 이전 Captures는 주석·노트로 통합(스키마 15) | Figure 자동 인식 |
| 22–27. 노트·AI | Markdown 노트, AI 5종(Claude API, OpenAI API, ChatGPT 계정(공식 Sign in with ChatGPT: 브라우저 로그인, 답은 ChatGPT 플랜 사용, 갱신 토큰만 키 저장소에), ChatGPT 계정(Codex), Ollama), 모델·추론 강도·Fast, 웹 검색(입력창 아래 지구본, AI 설정마다 기억: ChatGPT 계정·Codex는 처음부터 켜짐, API 키는 검색마다 요금이 붙어 처음엔 꺼짐. 켜져 있으면 각 AI의 자체 검색을 쓸지는 AI가 질문마다 판단(최근 연구·논문 이후 방법·자료에 없는 사실은 예시일 뿐)하고 웹 출처는 링크로 답함, Codex는 `web_search="live"`(끄면 "disabled"), OpenAI·ChatGPT 계정은 `web_search` 도구, Claude는 `web_search_20260209`(이전 모델은 `web_search_20250305`) 5번까지·링크 없이 인용한 페이지는 답 끝 Sources에, 검색어는 생각 줄에 "Searching the web: …", Ollama는 없음, 보낸 질문에 Web search 칩), 이미지·PDF/웹 영역 첨부(저장 안 함), 채팅마다 입력 중인 질문과 읽던 자리 기억(다른 채팅·탭에 갔다 와도 그 채팅의 질문과 위치가 돌아옴, 새 채팅은 새 채팅끼리, 고치던 질문은 남기지 않고 고치기 전 글로, Owelk가 켜져 있는 동안), Threads 패널(채팅 폴더: 논문별 자동 생성·직접 만들기·끌어 옮기기, 최근순·Manual 정렬(Manual은 끌어서 대화·Thread 순서를 정하고, 그 순서는 대화·Thread의 position 열로 다른 컴퓨터와 동기화, 새 것은 맨 위), 검색), 채팅에 여러 논문(ChatGPT·Claude 앱처럼 "들어가면 전부, 넘치면 검색": 첨부한 논문과 Collection의 논문(60편까지)은 고른 AI가 한 번에 읽는 양 안이면 몇 편이든 모든 쪽을 그대로 보냄(Claude 약 180만 자, OpenAI·ChatGPT·Codex 약 60만 자, Ollama 3만 자에서 지금까지의 대화를 뺀 만큼). 넘치면 논문마다 개요(색인에서 첫 부분(초록·서론)과 결론, 논문당 최대 4,000자 + 2,000자, 40편까지)와 질문에 맞는 구절로 바꾸고 보낸 질문 칩에 "Too long to send whole"을 표시, 그 대화의 다음 질문도 검색. 한 편만 넘치면 앞쪽부터 한도까지 보내고 잘렸다고 알림. 그래도 AI가 너무 길다고 거절하면 한 번 다시: 여러 편은 검색으로, 한 편은 앞 1/3로. 여러 편 중 열 수 없거나 글자가 없는(스캔) PDF는 건너뛰고 칩에 "Not read"로 알림. 질문 없이 넘치면(요약 같은 동작) 논문마다 개요로 답함. 여러 편을 읽는 동안 "Reading N papers…". 질문을 고치면 함께 보낸 논문·Collection도 다시 붙음. 라이브러리 전체는 항상 검색. 그래서 "전부 요약해줘"처럼 주제어가 없는 질문도 모든 논문에 닿음. 답의 Sources에는 인용한 것만. 4편 이상이나 Collection이면 칩 옆 Read each paper in full(2~8편)을 켜면 그 질문 하나만 논문마다 따로 요청해 본문(편마다 그 AI가 한 번에 읽는 양까지)을 읽고 질문에 맞춘 메모(쪽 인용 포함)를 받은 뒤 그 메모로 답함: 동시에 3편(Ollama는 1편), 진행 표시 "Reading each paper in full · 2 of 5 done", Stop은 읽는 중인 것까지 모두 멈춤, 답의 인용은 각 논문의 그 쪽으로 이동)·Collection·라이브러리 전체 첨부, 노트 첨부와 AI 노트 제안(고친 노트·새 노트를 카드로 보여 주고 Apply/Create를 눌러야 저장, Undo), Reading Guide(개요·읽는 순서와 논문 표시 제안: 하이라이트·코멘트·여백 글 상자·그림/표 영역 중 AI가 골라 씀, Settings › AI › Reading guide에서 Detailed(쪽당 1개쯤, 8~30개)·Concise(3쪽에 1개쯤, 5~12개), HIGHLIGHTS.md), 채팅 첨부(Library에 없는 PDF를 채팅에 붙이면 Library 목록·Owelk 사본·동기화되는 PDF·Recent·검색 색인에 넣지 않고, 같은 PDF가 Library에 있으면 그 논문으로; 답의 인용으로 열면 그대로 보이고 리더 위에 "Attached to an AI chat, not in your Library" + Add to Library, 파일·끌어다 놓기·Finder로 직접 열면 논문이 됨, 대화에 논문 없이 끌어다 놓은 PDF는 그 대화의 논문이자 첨부, 읽은 시간·검색에도 넣지 않음, 다른 컴퓨터의 같은 PDF 논문과 합치지 않음(그 논문이 Library에서 빠지지 않게), 스키마 24 `documents.chat_only`. 첨부 PDF와 채팅 사진은 공유 폴더로 다른 컴퓨터에 가서 그곳 데이터 폴더(`chat-files`, `ai-attachments`)에 놓이고 인용·사진 칩이 열림(사진은 기다리는 파일로 세지 않고, 가진 컴퓨터가 폴더에 없으면 실행마다 한 번 다시 넣음). 대화를 완전히 삭제해도 첨부와 그 위의 표시·링크는 남음(다른 컴퓨터에서 동시에 Library에 넣었거나 표시한 것을 잃지 않게). Settings › Library › Files의 Unused chat attachments → Clean Up…: 어떤 대화(휴지통 포함)·답의 인용·노트·표시·링크·Collection·Tag도 쓰지 않는 첨부만 확인 후 모든 컴퓨터에서 지우고, 받아 온 사본은 휴지통으로, 공유 폴더의 PDF와 하루 지난 쓰이지 않는 사진도 지움(사용자가 붙인 원래 파일은 그대로)), 선호 언어, 논문 비교표, 쪽별 번역·논문 요약, 탭·Collection AI 정리 | 라이브러리 전체에 묻기(v0.6) |
| 28–32. 데이터·기술 | C++20 + Qt Quick/PDF/WebEngine, 공유 폴더를 통한 컴퓨터 간 동기화(Google Drive·Dropbox·Syncthing, 항목별 나중 변경 우선), SQLite(라이브러리 스키마 24, 색인 5, 업그레이드 전 백업), 백업·복원, Markdown·BibTeX 내보내기, 단축키 변경, macOS·Linux·Windows 키 저장소, 로컬 설치 스크립트(macOS·Linux `install-local.sh`, Windows `install-local.ps1`, 모두 `tools/qt.txt`의 Qt 6.11.3 하나로 고정), Docker 빌드·테스트, 자동 테스트 9묶음(동기화 호환 포함)과 iPad XCTest | Linux/Windows 실기기, 배포 패키지 |
>>>>>>> theirs

## 우선순위

가볍고 빠름을 먼저 지키고, 기획서 순서보다 실제 사용 중 불편한 부분을 먼저 고칩니다. 기능별 사용법은 [README](../README.md)와 각 문서에, 변경 이력은 git 로그에 있습니다.

## 이번 단계 (2026-10-17): People 검색 제한 복구와 유사 후보

- People에서 보이던 `Semantic Scholar is busy`는 429 요청 제한 응답이었습니다. 한 번에 여러 표기를 조회하던 방식을 선택한 표기 한 번 조회로 줄이고, AI 번역 도착 후 자동 재검색을 제거했습니다. 로컬에서 변환할 수 있는 이름은 People 검색을 위해 AI를 추가 호출하지 않습니다.
- 입력 아래 최대 5개의 영문 표기 후보를 보여 줍니다. 후보를 누를 때만 그 표기를 조회합니다. 이는 확인된 인물 정보와 구분해서 표시하며, API가 반환한 실제 저자는 이름 유사도 우선으로 최대 5명을 보여 줍니다. ID가 다른 동명이인을 합치거나 자동 팔로우하지 않습니다.
- 진행 중 중복 요청을 합치고, 성공한 검색 결과는 앱 실행 중 최대 48개·10분 동안 캐시합니다. 429 응답의 `Retry-After`를 반영하고(없으면 60초), 남은 시간 동안 요청을 보내지 않으며 시간이 끝나면 Find와 후보 버튼을 다시 사용할 수 있습니다. 제한이 지속되면 다시 대기하며 자동 반복 요청은 하지 않습니다.
- 제한 중에도 검색 후보와 Semantic Scholar 웹 검색·Google Scholar 링크를 제공합니다. 검색 상태 문구를 줄바꿈해 잘리지 않게 했습니다. 공개 API의 공유 요청 제한은 앱에서 없앨 수 없으며, 웹 검색 결과나 홈페이지로 인물을 확인할 수 있습니다. [Semantic Scholar 요청 제한 안내](https://www.semanticscholar.org/product/api/tutorial).
- 검증: 전체 빌드 성공, 검색 C++ 검사 9개·People UI 10개·기존 한글 검색 UI 8개 통과(초기화/정리 포함). 모의 429 응답 후 대기·요청 억제·재시도 성공, 단일 조회·캐시·ID 중복 제거·상위 5명 정렬, 늦은 AI 응답이 재검색하지 않는 동작을 확인했습니다. 전체 ctest는 8묶음 중 6개 통과했으며, 기존 macOS offscreen 인쇄 대화상자 검사 실패와 Main/WebEngine 초기화 충돌 2개는 남아 있습니다. 실제 공개 API의 제한 해제 여부·검색 품질은 별도 실사용 확인이 필요합니다.

## 지난 단계 (2026-10-17): 한글 이름·주제 검색

- 공통 검색 변환을 Home·통합 검색·라이브러리·PDF 안에서 찾기·People·웹 검색·명령/단축키 및 AI 선택 목록 필터에 연결했습니다. 원래 검색어를 유지하고 한글 이름의 성/이름 순서·붙임표·대표 로마자 표기를 함께 찾습니다. 예: `김주현` → `Juhyun Kim`, `Ju-hyun Kim`, `Kim Juhyeon`. 원래 표기와 확장 표기의 결과를 합칠 때 중복을 제거하며, 날짜·태그·문서 범위 조건은 유지합니다.
- 주요 학술 용어는 로컬에서 확장합니다(`레이더 오도메트리` → `radar odometry`, `기계학습` → `machine learning` 등). For You의 arXiv 주제에도 같은 기본 용어를 적용합니다. 모르는 용어를 번역한 것처럼 꾸미지 않고 원문 검색을 유지합니다.
- 요청에 따라 설정·동의한 AI가 있으면 잠시 입력이 멈춘 뒤 검색어만 자동 번역해 영문 후보를 추가합니다. Settings → Search → Korean search → Translate search terms with AI에서 끌 수 있습니다. AI가 없거나 실패하면 로컬 검색을 유지하며 논문·노트 내용은 보내지 않습니다. 응답은 현재 검색어에만 적용하고 모델별 메모리 캐시와 중복 요청 방지로 반복 요청을 줄입니다. 실제 번역 품질과 과금은 선택한 제공자에 따릅니다.
- 최초 People 구현의 여러 표기 순차 조회는 위 단계에서 단일 조회와 선택형 후보로 변경했습니다. PDF 찾기는 Qt가 반환한 원문 위치·도형을 합쳐 다음/이전 이동과 강조 표시를 유지합니다.
- 검증: 전체 빌드 성공, 한글 검색 C++ 5개·독립 UI 6개 시나리오 통과(초기화/정리 포함 각각 7·8), 기존 PDF 리더 54·People 8·팔레트 18개 검사 통과. 전체 ctest는 8묶음 중 6개 통과, 기존 macOS offscreen 인쇄 타임아웃과 WebEngine 초기화 충돌 2개는 지속됩니다. 실제 Semantic Scholar 결과 품질과 실제 AI 번역 품질은 모의 응답 검사와 별도로 실사용 확인이 필요합니다.
- 한계: 규칙과 기본 어휘만으로 모든 개인 영문 표기·모든 학술 용어를 보장하지는 않습니다. 이름 일치는 인물 확인이 아니므로 소속·홈페이지를 확인해야 합니다. 이름 변환 참고: [국립국어원 로마자 표기](https://m.korean.go.kr/front_eng/roman/roman_01.do), [Unicode 한글 정규화](https://unicode.org/faq/korean.html).

## 이번 단계 (2026-10-16): People에서 사람 확인하기

- Settings → For You → People의 검색 결과와 기존 팔로우 행에 펼치기/접기 화살표를 추가했습니다. 펼치면 소속, 등록된 Homepage, 선택한 저자 ID의 Paper List(Semantic Scholar), Search Google Scholar를 보여줍니다. 홈페이지가 없는 기록은 Search for Homepage로 이름과 알려진 소속을 검색합니다. 검색 링크를 개인 홈페이지로 표시하지 않습니다.
- 링크는 기본 브라우저로 열어 검색 목록과 팔로우 상태를 유지합니다. 소속이 없으면 미등록 안내, 조회 실패 시 재시도와 대체 검색 링크를 제공합니다. 키보드로도 펼치고 접을 수 있습니다.
- 검색은 작은 프로필 필드를 함께 받고, 기존 팔로우는 펼칠 때만 조회합니다. 앱 실행 중 최대 48명까지 캐시하고 진행 중 중복 요청을 합칩니다. 전체 논문 목록은 내려받지 않으며, 기존 팔로우 저장·동기화 형식은 그대로입니다.
- 데이터 필드: [Semantic Scholar Academic Graph API](https://api.semanticscholar.org/api-docs/). 홈페이지는 해당 저자 기록에서 받은 HTTP(S) 주소만 사용합니다.
- 검증: 전체 빌드 성공, 신규 People UI 시나리오 6개 통과(초기화/정리 포함 8), 저장소 테스트의 프로필 파싱·캐시·중복 요청·재시도 검사 통과, offscreen 렌더링 확인. 전체 ctest 7묶음 중 5개 통과; 기존 macOS offscreen 인쇄 타임아웃·전체 리더 WebEngine 초기화 충돌은 지속됩니다. 별도 Settings 테스트는 For You 포함 14개 통과/ChatGPT 시작 로그인 응답 검사 1개 실패입니다.

## 이번 단계 (2026-10-12): 손에 익게

- For You(원본 x-or-b에서 가져옴, 아이콘은 하트): 팔로우한 주제(단어 + arXiv 분야)는 arXiv에서, 팔로우한 사람(이 저장소에서 추가: Settings › For You › People에서 이름으로 찾아 맞는 사람을 고름, Semantic Scholar 저자 기록; Google Scholar에서 팔로우하는 사람을 여기서 다시 고르면 됨)은 그 사람의 기간 안 새 논문(저자 논문 목록의 날짜 → 새 것만 paper/batch로 자세히), 팔로우한 Collection은 Semantic Scholar 추천(그 Collection에서 arXiv ID·DOI가 있는 논문 최대 50편)으로 새 논문을 찾음. 이미 Library에 있거나 Dismiss·Add한 논문, 기간(1·7·30일, 기본 7일)보다 오래된 논문은 빼고, 출처마다 5·10·20편(기본 10), 대기 목록 300편까지. arXiv 요청 사이 3초. Check Now, 또는 하루 한 번 자동(앱을 연 뒤 잠시 후, 동기화 중이면 기다리고 다른 컴퓨터가 오늘 이미 확인했으면 건너뜀). Explain with AI: 새 논문 최대 40편의 제목·저자·연도·abstract(1,200자)와 팔로우 정보를 AI에 보내 0~100점과 25단어 이내 이유(AI 언어 설정)를 받아 점수 순으로(켜는 스위치가 보내기 동의). Home: Continue Reading 아래 새 논문 5편(팔로우가 없으면 설정으로 가는 한 줄, 새 논문이 없으면 숨김). Library › For You 탭(`Papers · For You · Notes · Trash`): 가운데 920px 열, 기간 칩(All·Today·This week·This month), Select(Add·Dismiss), 출처별 보기, 줄마다 제목 → AI 이유 → "Lovelace et al. · 3 days ago · 출처", 마우스를 올리면 Add·Dismiss, 클릭하면 abstract 전체와 Add to Library·Open Page·Dismiss. Settings → For You에 주제·Collection·자동 확인·AI·기간·목록 유지 기간(7·15·30·60일·항상, 기본 30일)·출처당 편수·Check Now. Collection 우클릭 "Follow in For You". Add: PDF를 받아(arXiv PDF 또는 공개 PDF, 진짜 PDF인지 확인) Paper names 구성으로 이름 짓고 Collection 추천이면 그 Collection에, 제목·저자·연도·DOI·arXiv ID를 채움. 무료 PDF가 없는 논문(Semantic Scholar가 DOI 링크만 줌)은 "No free PDF"로 표시되고 Add 대신 Get PDF on Its Page(여러 편 Add에서는 빠지고 알림). 직접 받기가 실패하거나 PDF가 아닌 답이 오면 그 PDF 주소를 웹 탭에서 받음(이유를 알림). For You에서 연 논문 페이지 탭은 거기서 받은 PDF를 열지 않고 Library에 안 읽음으로 넣은 뒤 닫히고, 그 PDF는 Add처럼 제목·저자·연도·Collection을 받으며 목록에서 빠짐(Home에서 연 페이지도 같음). Preview(열린 논문 또는 마우스를 올렸을 때의 눈 아이콘): PDF를 캐시(`<data>/foryou-preview`, 일주일)에 받아 목록 오른쪽에 보여주고 목록은 왼쪽으로; 미리보기 중 다른 논문을 누르면 그것을 보여줌; 위에 Add to Library·Dismiss·닫기(Esc); 핀치·⌘/Ctrl+휠은 모든 쪽을 함께 확대(포인터 아래 위치 유지); Add는 미리 받은 파일을 다시 받지 않고 씀. abstract는 For You 목록에 있는 동안만 보임. 주제·팔로우·찾은 논문·AI 이유·Dismiss/Add 기록은 동기화(스키마 18: foryou_topics·foryou_follows·foryou_items·foryou_meta, 스키마 19: foryou_people; 이 저장소의 18은 우리 17 위의 For You 표만, 원본의 18과는 다른 단계). 기간·자동 확인·유지 기간·편수는 컴퓨터마다. 밖으로 나가는 것: arXiv에 주제 단어·분야, Semantic Scholar에 팔로우한 Collection 논문의 arXiv ID·DOI와 찾는 사람 이름·팔로우한 사람의 저자 ID, AI(켰을 때)에 새 논문의 제목·abstract와 팔로우 정보.
- AI: Chat이 Thread에 모임(논문마다 자동 Thread, 여러 논문을 묶는 나만의 Thread; 스키마 17).
- AI Thread 정리: 모든 Thread(General·논문·나만의)에 `…` 버튼(행에 마우스를 올리거나 선택했을 때, 위쪽 제목 줄 오른쪽)과 우클릭 메뉴: New Chat, Rename…(나만의), Merge Into ▸(다른 Thread로 Chat을 옮겨 합침), Delete ▸ 하나(빨간색)를 누르면 두 가지로 나뉨: Delete Thread and Chats…(Chat은 Library의 Trash로, 되살릴 수 있음), Delete Thread, Keep Chats…(나만의 Thread는 Chat이 각 논문 Thread로, 논문 Thread는 General로; General은 남길 곳이 없어 흐리게). 지우는 항목은 빨간색이고, Thread를 지울 때와 Chat 여러 개를 한 번에 지울 때(메뉴·Delete 키)는 먼저 확인(Chat 하나는 바로 Trash로). Chat 행에도 `…`. Threads 목록에서 Thread 왼쪽 화살표로 그 자리에서 펼치면 그 안의 Chat들이 들여쓰기로 보이고(선택은 그대로), 누르면 그 Thread에서 열림(우클릭은 Chat 메뉴). All Chats는 이미 전부라 펼치지 않음. 논문 Thread(와 논문에 대한 Chat)의 `…`/우클릭 맨 위: 그 논문이 다른 탭에 열려 있으면 `Go to Paper`(그 탭으로, 분할 화면의 다른 쪽이어도), 닫혀 있으면 `Open Paper`, 파일이 없어졌으면 `Locate PDF…`(앞에 보고 있는 논문이면 안 보임). 논문 Thread는 Chat이 있는 동안만 있음: 마지막 Chat을 지우거나 옮기거나 합치면, 또는 Thread를 지우면 앞에 열린 논문이어도 사라지고(빈 Thread도 지울 수 있음), 그 논문에 새로 물으면 다시 생김. 질문은 보내는 순간 Chat에 저장(제목만 있는 Chat이 남지 않음). 답을 기다리는 중에 목록으로 돌아가거나 다른 Chat을 열어도 답은 계속 와서 저장되고(목록에 "Answering…", 끝나면 알림), 다시 열면 이어서 보임. 답을 못 받은 질문은 그대로 남고 아래에 이유(또는 Stopped.)를 표시, 이어 묻기에는 답이 있는 대화만 보냄. Chat은 General·논문 Thread로도 옮길 수 있고 옮긴 곳에 남음. Thread 목록에서 질문하면 그 Thread에 새 Chat(논문 Thread는 그 논문, General은 논문 없이, All Chats는 앞에 열린 논문의 Thread, 없으면 General). 좁은 패널의 Threads 목록 아래에도 질문 칸. Chat을 열면 맨 아래(가장 최근 질문)부터 보이고, 답이 와도 보던 자리를 지킴.
- 단축키 한눈에 보기: `?`, `⌘/`, 상태 표시줄 `?`, Help 메뉴, `/shortcuts`(`/list`).
- AI 채팅에 여러 논문(원본 x-or-b에서 가져옴): 첨부(클립) 메뉴의 `Papers…`(열린 탭의 논문이 먼저, 그다음 Library; 여러 편을 골라 Attach), `Collection…`, `Whole Library`. Library의 논문이나 PDF를 AI 패널에 끌어다 놓아도 됨. 3편까지는 통째로 읽고(한 편 분량을 나눠 씀), 그보다 많거나 Collection·라이브러리 전체면 질문마다 답에 맞는 구절을 찾아 보냄(Chat의 논문도 함께). 여러 편일 때 인용은 `[P2 p. 3: "…"]`처럼 어느 논문인지 표시되고 그 PDF의 그 쪽으로 링크(P1은 Chat의 논문). 다시 연 Chat은 마지막 질문이 찾던 곳(Collection·라이브러리·여러 논문)에서 계속 찾음. 첨부한 논문은 그 Chat과 연결됨. Thread 목록 아래에서 첨부하고 물으면 그 Thread의 논문 다음(P2부터)으로 들어감.
- Library 선택 모드(원본 x-or-b에서 가져옴): Add 옆 체크 버튼으로 켜면 클릭으로 논문을 고름(열리지 않음). 바에 Select All / Delete(고른 게 있을 때) / Done, Esc로 나가고 Delete·Backspace는 고른 논문을 Trash로(입력 칸에서는 글자 지우기). 모드 밖 ⌘/Ctrl-클릭·Shift-클릭은 그대로. 목록의 논문을 끌면 포인터를 따라다니는 라벨이 생기고 왼쪽 Collection(또는 AI 패널, Library 패널)에 놓을 수 있음.
- 뒤로/앞으로(원본 x-or-b에서 가져옴): 브라우저처럼 다녀온 곳(Home, 탭: Library·논문·노트·웹 페이지)을 오감. 앞의 탭 안에서 갈 곳(웹 탭의 이전 페이지, 논문의 링크·인용 이동)을 먼저 따르고, 그다음 장소 사이. 상태 표시줄 왼쪽 끝의 `<` `>`, `⌥←`/`⌥→`(Windows·Linux `Alt+←`/`Alt+→`), View 메뉴. 새 곳으로 가면 앞쪽 기록은 지워짐.
- 단축키 설정(Settings → Shortcuts)을 종류별 섹션으로(Search and places·Tabs·Splits·Panels·Reading·Notes and AI; 원본 x-or-b에서 가져옴). 새로 바꿀 수 있는 키: 이전/다음 쪽(`⌘[`·`⌘]`), 뒤로/앞으로, Fit Width(`⌘0`), Fit Page(`⌥⌘0`), Highlight Selection(`⌃⌘H`, Windows·Linux `Ctrl+Alt+H`), Comment(`⌃⌘M`), Dark Pages(`⇧⌘D`), Ask AI(`⇧⌘A`: 선택한 글, 없으면 앞의 논문에 새 Chat), 패널 열고 닫기(Library `⇧⌘E`, Document `⇧⌘O`, Annotations `⇧⌘M`, AI `⇧⌘I`). View 메뉴에도 있음.
- 논문에서 `←`/`→`는 이전/다음 쪽(새 쪽의 맨 위로). 쪽이 보기보다 넓으면 먼저 옆으로 움직이고 가장자리에서 쪽을 넘김. 입력 칸에 커서가 있으면 그 칸이 방향키를 씀. 단축키 시트에도 표시.
- 저장된 탭 중 열 수 없는 것만 빼고 나머지를 엶(전부 못 읽으면 탭 없이 시작, 원래 세션은 한 번 보관).
- PDF 끌어 넣기: 창 어디에 놓아도(Finder·다운로드 폴더·브라우저 다운로드 목록) PDF 폴더로 옮기고 Library에 추가, 6개까지는 탭으로 엶. 폴더는 Collection으로 가져오고, 웹 주소는 웹 탭. Settings → Data에서 옮기기/복사 선택.
- PDF 폴더 바꾸기: Settings → Data → PDF folder → `Change…`. 이미 있던 PDF도 새 폴더로 옮기고 주석·노트 연결은 그대로.
- 추가할 때 중복 확인: 끌어 넣거나 + (Add PDFs…·Add Folder…)로 추가할 때, 웹에서 받을 때 이미 있는 논문(같은 파일, DOI·arXiv 번호·제목이 같은 논문)이면 묻고, `Open It`은 있는 것을 열고 그 파일 이름을 알려 줌. 폴더째 끌어 넣기(하위 폴더 포함)와 메뉴로 추가한 PDF도 PDF 폴더로 옮김(Settings → Data → Adding PDFs에서 복사로 바꿈).
- 논문 이름(파일 이름·보이는 이름): Settings → Data → Paper names에서 제목, 첫 저자 성(여러 명이면 "et al."), 연도(4자리일 때만), arXiv ID를 각각 켜고 끄고 순서를 바꿈(예시 미리보기, 원본 x-or-b의 방식). " - "로 잇고 파일 이름에서는 제목을 120자에서 다른 부분이 쓴 만큼 줄임(최소 40). 기본값은 저자·연도·제목(`Vaswani et al. - 2017 - Attention Is All You Need`). Library·탭·검색에 보이는 이름도 같은 구성(웹 페이지는 원래 제목, 내보내기와 AI에 보내는 제목은 논문 제목 그대로). PDF 폴더의 파일은 논문 정보가 생기거나 바뀌거나 구성을 바꾸면 그 이름으로 바뀜(같은 이름이면 번호; 한동안 탭에 열려 있던 논문은 다음 실행 때; Settings → Data의 Name files after their papers로 끔). 다운로드, 논문 메뉴 `Rename File After Paper`, Library 선택 `Rename Files After Papers`, `Rename Now`도 같은 구성(모두 이미 그 이름이면 그렇다고 알림; 같은 이름 옆의 "이름 (1)"은 실행할 때마다 번호가 바뀌지 않고 그대로). Owelk PDF 폴더의 파일만 바꾸고, 노트·주석은 그대로.
- Windows 설치: `tools/install-local.ps1`(x-or-b의 스크립트에 winget이 자기 자신을 부르던 문제와 32비트 PowerShell 문제 수정).
- 웹 검색: Home 웹 검색 칸 오른쪽에서 Scholar·arXiv·Google·DuckDuckGo를 바로 고름. 어디서든 `arxiv: 단어`, `scholar: 단어`로 한 번만 다른 곳에서 검색. Settings → Web → Search engines(원본 x-or-b에서 가져옴): 엔진마다 작은 accent 알약 `Default`, 눈 아이콘으로 Home 엔진 버튼에서 숨기기(숨기면 줄 그은 눈에 흐리게, 기본 엔진은 항상 보임), 직접 추가할 때 `google.com` 같은 사이트만 쳐도 검색 주소와 이름이 채워짐(%s 주소도 그대로 됨).
- Google 계정: Settings → Web → Google account. Sign In…은 Settings를 닫고 Google 로그인 페이지를 웹 탭으로 엶(비밀번호는 Google 페이지에 직접 입력, Owelk는 모름). 웹 탭들은 하나의 영구 프로필을 쓰므로 한 번 로그인하면 Scholar·YouTube·Google이 모든 웹 탭에서, 다시 켠 뒤에도 로그인 상태. 상태는 프로필 쿠키로 판단(시작 때는 프로필의 Cookies 파일을 읽기 전용으로 읽고, 이후에는 쿠키 변화를 따라감; 엔진은 페이지가 하나 열리기 전에는 저장된 쿠키를 알려 주지 않음). Sign Out은 Google·YouTube 쿠키를 지움, Account…는 myaccount.google.com. Google이 내장 브라우저의 로그인을 막는 경우가 있어 로그인 페이지(accounts.google.com)만 지금의 Firefox로 보이게 함: 요청의 User-Agent와, 그 페이지의 스크립트가 보는 navigator(userAgent·platform·vendor 등, userAgentData·window.chrome 없음)가 서로 맞게(Sign in as Firefox, 기본 켬, qutebrowser와 같은 우회; 버전은 달력을 따라감: 2026-10-12의 158부터 4주마다 하나씩, 오래된 Firefox는 Google이 거절하므로). Google이 "브라우저 또는 앱이 안전하지 않을 수 있습니다"(…/signin/rejected)를 보이면 무엇을 해 볼지 알림(Sign in as Firefox를 반대로).
- 가볍게: Release 빌드는 기호를 빼고(macOS `-dead_strip -x`, Linux `--gc-sections --strip-all`, 숨김 visibility) -O2, MicroTeX는 크기 최적화, 글꼴 리소스 압축. Windows 설치는 번역·VC 설치 파일·소프트웨어 OpenGL·D3D 컴파일러·쓰지 않는 플러그인·WebEngine 개발자 도구를 빼고 복사. 실행 중에는 설정값·키체인·최근 논문을 메모리에 두고, 목록 행마다 읽던 읽기 위치를 열 때 읽으며, 본문 색인 진행은 문서 목록과 따로 알리고, 노트 저장은 링크가 그대로면 링크를 다시 쓰지 않음. 쓰지 않던 코드(폴더 가져오기 옛 경로, 웹 문서 등록, 신호·속성 몇 개, include) 정리.
- 제목 표시줄: macOS와 Windows 11의 시스템 제목 표시줄(창 버튼 있는 줄)이 테마의 창 색을 따르고, 버튼·제목은 밝게/어둡게 맞춤(Windows 10은 밝게/어둡게만). Settings → Appearance → Theme의 "Title bar in theme colors"로 끔. 같은 곳의 Customize…로 지금 테마를 복사한 Custom 테마를 만들고 바로 아래에서 창·제목 표시줄, 사이드바, 문서, 메뉴, 글자, 선, PDF 주변 색을 고름.

## 이번 단계 (2026-10-10): 구조 단순화

- Workspaces 제거: 논문이 있던 워크스페이스는 같은 이름의 Collection이 됩니다(스키마 14, 업그레이드 전 백업).
- Captures를 주석으로 통합: 문장 캡처는 하이라이트, 영역 캡처는 새 영역 주석(캡션·메모 유지), 웹 캡처는 그림이 든 노트가 됩니다(스키마 15, 같은 ID·링크 유지). 새 `Mark Region` 도구, AI의 PDF·웹 영역 첨부는 저장하지 않는 그림.
- Document 패널 네 칸: Contents(Outline·Pages), Annotations(이 논문에 대한 노트 + 모든 주석; 리더 옆 메모 열을 대신함), Symbols, Related(Library·Cites·Cited by). 새 노트는 논문 옆 분할에 링크와 함께 열림.
- AI 답변 Save as Note: 질문 인용, 이 논문의 노트에 덧붙이기. 노트의 AI 링크는 휴지통이면 Restore 안내, 영구 삭제면 회색 `Deleted conversation`.
- Library: Papers · Notes · Trash, 논문·노트·AI 대화를 함께 담는 휴지통(지울 항목을 링크한 노트가 있으면 먼저 알림, 기간이 지나면 노트도 자동 삭제). Library 패널이 Library의 고르는 곳: All Papers·Favorites·Unsorted·Unread·Reading·Read·Collection·Tag를 누르면 Library 탭(없으면 열림)의 목록에 그 논문들이 나오고, 탭이 앞에 있는 동안 그 줄이 강조됨. 패널이 열려 있으면 Library 탭의 자체 사이드바는 숨고 목록 위에 지금 보이는 것의 이름(하위 Collection은 "상위 › 하위")이 나옴; 패널을 닫으면 사이드바가 다시 나옴. Collection은 하위 Collection으로 접히고 펼쳐짐(패널과 사이드바가 같은 상태를 씀, 이 컴퓨터의 설정 `library.openCollections`): 화살표는 접기/펴기만, 이름을 누르면 보여주면서 펼치고, 보이는 중에 다시 누르면 접힘; 다른 곳에서 고른 Collection은 상위가 펼쳐져 보임. Collection 우클릭은 Add PDFs·New Sub-collection·Rename·Follow in For You·Delete. 그 밖에 Notes(+)와 폴더/최근 파일. 탭에서 필터를 바꾼 뒤에도 패널에서 고른 것이 목록에 그대로 반영됨(탭과 목록의 필터가 어긋나던 문제 수정).
- Home: 검색창 하나(라이브러리 결과와 웹 행: 주소·`arxiv:` 같은 엔진 접두어면 웹이 맨 위, 단어면 맨 아래, Ctrl/⌘+Return은 웹, 엔진 칩은 칸 오른쪽 끝, Cmd+K 팔레트도 같은 웹 행), 이어 읽기 카드, Collections | Recent Papers, Notes | AI Conversations(마지막으로 연 순서, 고정 자리 안에서 상자가 항목 수만큼). 본문 색인 상태는 색인 중·실패일 때만 보이고 Settings → Search로 옮김. 색인 목록(원본 x-or-b에서 가져옴): PDF가 사라진 논문은 휴지통 버튼으로 Library에서 빼고(여럿이면 위의 Remove N Missing), Locate the original PDF는 재연결 창을 다시 엶. 다른 컴퓨터에서 지워진(동기화로 들어온) 논문이나 Library에 없는 항목은 동기화 뒤와 시작 25초 뒤 이 컴퓨터의 색인에서도 빠짐.

## 지난 단계 (2026-10-09): 어려운 부분 읽기 돕기

- 그림·표·알고리즘·수식 위에서 우클릭하면 `Ask AI about Figure 3`처럼 그 대상을 찾아(캡션·번호·영역, 2단 쪽은 단 단위) 이미지와 이름을 AI 대화에 첨부합니다. 열려 있는 대화가 있으면(패널이 숨겨져 있어도) 거기에, 없으면 그 논문으로 새 대화를 엽니다. 선택한 글과 PDF·웹 영역도 같습니다.
- 우클릭은 상황별로 필요한 것만 보여 줍니다(선택 / 대상 위 / 빈 본문). 채팅 첨부 메뉴는 This Paper · Region of the PDF · Image.
- Gloss: 선택한 단어는 문맥상 뜻과 번역, 문장은 번역을 옆 팝업에 바로 보여 줍니다(빠른 모델, 대화에 남기지 않음).
- Document 패널 Symbols 칸: 논문의 기호 목록(뜻, 정의된 쪽 / Background, 누르면 정의 문장으로 이동·강조·Back). 마지막으로 앞에 있던 PDF의 것이 계속 보입니다: 채팅·웹·노트 탭이나 Home을 눌러도 그대로이고 다른 PDF를 눌러야 바뀝니다. 채팅이 앞에 있을 때 기호를 누르면 그 논문 탭이 앞으로 옵니다. 목록이 있으면 기호에 마우스를 올릴 때 뜻이 뜹니다(글리프 어디서나 인식). Related에 연결된 노트를 합쳤습니다.
- Settings → AI: 기본 모델·추론 강도를 목록에서 고름, 설명 수준(쉽게·예시 / 간단히), 모든 질문에 붙는 추가 지시, Gloss 모델·추론 강도(Gloss 창에서도 바꿈).
- AI 패널: 지난 질문 위에 함께 보낸 첨부(논문·선택·그림 이름과 미리보기, 마우스를 올리면 크게)가 보입니다. 대화는 여러 개 골라 휴지통으로 옮기고, Library의 Trash(논문·노트·AI 대화를 함께)에서 되살리거나 영구 삭제합니다(30일 뒤 자동 삭제).
- 논문 본문은 요청 맨 앞에 두고 캐시 표시를 붙여, 같은 논문에 대한 반복 질문 비용을 줄였습니다(Claude·OpenAI).
- 웹에서 받은 PDF는 `제목.pdf`로 저장합니다(Settings → Web에서 웹사이트 이름으로 되돌림).

## 지난 단계 (2026-10-08): 컴퓨터 간 동기화

- Settings → Data → Sync에서 공유 폴더(Google Drive·Dropbox·Syncthing 등)를 고르면 논문·PDF·주석·노트·Collection·Tag·읽기 위치·AI 대화를 다른 컴퓨터와 맞춥니다. 설정·세션·검색 색인은 각자 둡니다. 자세한 내용은 [SYNC.md](SYNC.md).
- 컴퓨터마다 자기 변경 기록만 쓰고(충돌 사본 없음), 항목별로 나중 변경이 남습니다. 양쪽에 같은 PDF가 있었다면 하나로 합칩니다. 동기화를 켜기 전에는 아무 비용이 없습니다.
- 그 밖에: 라이브러리 전체·Collection에 묻기(쪽 인용), 답변 도착 알림 카드, 웹 탭 상태 유지, 주석 크기 조절·텍스트 상자 글자 크기, 인용 미리보기 목록.
- PDF 보관(`문서/Owelk Library/Papers`, 원본은 그대로)과 Library 휴지통(되살리기, 7·30일 뒤 자동 비우기).
- AI 패널: 채팅형 질문 말풍선, 선택 가능한 답변, 질문으로·최신으로 이동, LaTeX 수식(MicroTeX), 생각 과정 요약(접힘), 답변 한도 64k와 잘림 표시.

## 지난 단계 (2026-10-06): 정리·읽기 편의

- 탭: 세로 탭(너비 조절, 그룹 접기·이름, 접은 레일에서 논문은 제목 첫 글자 타일), 탭 영역 빈 곳 우클릭(새 탭·정렬·중복 닫기·AI 정리·가로/세로 전환), Edge식 그룹.
- Library 패널(Collections·Workspaces·Tags·Folder)과 Collection 만들기·이름 바꾸기·삭제, 끌어 놓기, Unsorted·넣을 곳 제안·여러 논문 선택.
- 논문 추가: Collection 안에 바로 추가, 폴더 한 번에(하위 폴더를 Collection 트리로). 삭제는 `Delete Paper` 하나(Library › Trash에서 되살리기, 7·30일 뒤 자동 비우기 또는 직접 비우기).
- AI 주제별 정리(기존 Collection 재사용·새로 만들기, Apply 전에는 아무것도 안 바뀜).
- 읽기: 인용·그림·표·수식 참조에 포인터를 올리면 대상 미리보기(링크가 없거나 깨진 출판사 PDF는 본문 글자에서 찾음), Fit Page 보기, `⌘[`/`⌘]` 쪽 넘김, 페이지 옆 노트, 주석 실행 취소.
- AI 정리 제안(탭·Collection)은 Apply 전에 항목 단위로 고칠 수 있습니다(빼기·옮기기·새 그룹).
- 그림·표 미리보기는 그림/표 자체를 단에 맞춰 보여 주고 카드 안에서 스크롤. 인용 카드의 Find Paper(DOI·arXiv·검색).
- AI 논문 비교표(열 지정, 노트로 저장), Semantic Scholar 인용 관계(Cites·Cited by, Library 표시, 한 달 캐시).
- 앱: 아이콘(macOS·Windows·Linux), Finder에서 PDF 열기·실행 중인 창으로 넘기기, 닫을 탭이 없으면 ⌘W로 창 닫기.
- 참조: 여러 논문 인용(`[12–14]`)은 항목 목록, 링크 있는 PDF도 Find Paper, 링크·미리보기·목차로 이동한 뒤 `Back to p. N`·⌥←로 돌아가기.
- 두 줄짜리 글자 묶음을 주는 PDF에서 선택 영역 높이가 두 배가 되던 문제 수정. 선택 없이 우클릭: AI로 묻기·쪽별 번역·논문 요약.
- 설치: `tools/install-local.sh`(macOS·Ubuntu).
- 핀치 후 다시 그리는 동안 배경 PDF 작업(색인·논문 정보)이 기다리고, 이미 보이는 쪽에는 로딩 표시를 띄우지 않습니다(논문 추가 중 다시 그리기 250–305ms → 112–115ms).

## 지난 단계 (2026-10-05): 디자인 개편

- 테마 엔진(`Theme`, 7종 + 사용자 테마, 강조색 7, 글자 크기 11–17, Dark pages), 앱 전체 컨트롤 스타일 `OwelkStyle`(호버·선택·포커스·주요 버튼 한 가지씩), 아이콘 글꼴(Lucide 일부) 하나와 `IconButton`, 글자 대신 아이콘.
- 목록 행 구분선·둥근 그룹 카드·알약 탭·공통 칩, 잘린 글자 호버 툴팁, 메뉴 너비 자동.
- 우클릭 규칙 통일(논문 메뉴 하나, 탭 종류별 메뉴, 위험 동작은 맨 끝 빨강), 중복 ⋯ 제거, 형광펜·그리기 색은 도구 우클릭, 페이지 우클릭은 그 위치의 동작만.
- Settings 카테고리화(Appearance·Web·Search·AI·Shortcuts·Data). 인쇄: 프린터가 없으면 인쇄용 PDF 저장.
- 가만히 있어도 CPU를 쓰던 계정 확인 루프를 없앴습니다(시작 후 CPU 3.6초 → 0.7초, 메모리 −15MB).

## 지난 단계 (2026-10-04): v0.5와 v1 마무리

- 플랫폼: Linux·Windows 지원(키 저장소, 경로, Codex 실행, 글꼴, 단축키 기본값), CI 3종, 설치 규칙. 인쇄 수정(한 번 검증·300dpi·대화상자 앞에).
- v0.5: 검색 순위, 선택적 의미 검색, 관련 논문·노트, 이름 있는 탭 그룹, AI 탭 정리.
- v1: 암호 PDF, OCR(Tesseract), 백업·복원·비정상 종료 복구·편집 초안, Markdown·BibTeX·주석 PDF 내보내기, 단축키 변경, DocumentAnchor.

## 검증

C++ 테스트(저장·마이그레이션·색인·재연결·주석·인쇄·주석 PDF·AI·의미 검색)와 offscreen UI 테스트(리더·작업 공간·웹·라이브러리·노트·AI 패널·검색 등)를 실행합니다. 웹·AI·의미 검색·OCR은 로컬 서버와 가짜 실행 파일로 검증하며 실제 키·계정·엔진은 사용자 확인이 필요합니다. 색인 DB 2→4 업그레이드를 실제 데이터 사본으로 확인했습니다.

## 다음 단계

**실사용 확인(Mac↔Ubuntu 동기화, Linux·Windows CI 결과, 의미 검색·OCR 실제 엔진, 백업 복원) → iPad 검토.** 세부 항목은 [NEXT.md](NEXT.md)에 있습니다.

## 2026-10-16: 원문 이동 전 확인

- AI 답변·노트의 원문/하이라이트 링크, PDF 내부 링크·참조 미리보기를 누르면 `Go to source?` 확인창을 표시합니다. `Cancel` 또는 Esc는 현재 위치와 이동 기록을 유지하고, `Go to Source`만 실제 이동합니다.
- 같은 PDF의 참조·AI 인용 이동은 기존 `Back to p. …`/뒤로 가기를 유지합니다. 일반 페이지 넘김·목차·검색에는 확인창을 추가하지 않습니다.
- 변경 전: 링크 클릭 즉시 이동. 변경 후: 링크 클릭 → 확인 → 이동 또는 현재 화면 유지.

- 검증: 빌드 성공. 리더 확인/취소/미리보기/복귀 4개와 작업공간 인용/노트 이동 2개 테스트 통과. store_and_pdf, paper_index, source_relink, ai_providers, semantic_search 통과.
- 전체 검증 한계: annotations 실행이 완료되지 않아 중단. Main을 만드는 UI 테스트는 테스트 시작 전 SIGSEGV로 종료되며, 변경 전 커밋의 QML에서도 동일하게 재현됨. 이번 기능은 Main 대신 DocumentWorkspace를 직접 사용하는 별도 offscreen 테스트로 확인.

## 2026-10-16: 읽기 보조 개선
- Gloss: 선택 좌표·쪽·파일 스탬프·제공자·모델·추론 강도·언어별 캐시. 실제 선택 위치에서 문맥을 추출하고, 닫힌 요청의 늦은 답변은 무시합니다.
- 검증: 빌드, Gloss 캐시 분리 및 모의 AI 응답 테스트 통과.
- 참조/주석: 참조가 아닌 본문에서는 문서 전체를 추출하지 않고, 오래된 호버 요청은 페이지 경계에서 중단합니다. 참조 텍스트 캐시는 파일 스탬프로 무효화합니다. 주석 로컬 변경은 해당 문서 리더만 갱신하고, 새 결과가 도착할 때까지 기존 표시를 유지합니다(전체 동기화·재연결은 전체 갱신 유지).
- 검증: 참조 탐색, 미리보기, 주석 저장·삭제·실행 취소 테스트 통과.
- 논문 길잡이: 리더 More/페이지 우클릭의 Paper Guide with AI. 기존 대화에 연구 질문→방법→결과→한계→그림·표를 간결하게 표시하며, 원문 인용 링크는 이동 확인창을 사용합니다. 저자 명시 한계/AI 추론은 별도 소제목으로 구분하고, 자료에 없는 근거는 생성하지 않도록 요구합니다.
- 검증: 길잡이 프롬프트·언어·인용 규칙 테스트 통과. 실제 모델의 답변 품질은 별도 실사용 확인 대상입니다.
- 집중 읽기: F8/View → Reading Focus/상태 표시줄 Focus로 패널·가로/세로 탭·리더 도구를 숨기고 복원합니다. 배치 설정은 수정하지 않습니다. AI나 패널을 명시적으로 열면 집중 읽기를 종료합니다.
- 확대 메뉴의 Fit Left/Right Column은 수동 단 맞춤(재배치 없음)입니다. More → Reading Bar는 포인터 줄에 임시 표시를 띄우며 주석을 저장하지 않습니다.
- 검증: 집중 읽기 도구 복원·페이지 유지, 좌우 단 전환·원본 좌표 유지, 원문 이동 회귀 테스트 통과.
- 그림·표·수식 고정: 참조 미리보기 Pin 또는 대상 우클릭 Pin for Reference. 본문 스크롤과 별개로 우측 카드에 유지하며 Unpin/닫기 또는 PDF 변경으로 해제합니다. PDF 원본이나 주석을 만들지 않는 세션 기능입니다.
- 검증: 고정 중 페이지 이동·미리보기 종료에도 유지, 명시적 해제와 다른 문서 전환 테스트 통과.
- 이어 읽기 맥락: 리더 More → Reading Checkpoint…에서 다음에 확인할 내용을 500자까지 저장합니다. Home의 Continue Reading에 메모·최근 표시·최근 질문을 함께 표시합니다. 이 메모는 현재 컴퓨터 설정에 저장되며 PDF 원본·기존 노트는 수정하지 않습니다.
- 검증: 재실행 복원·논문별 분리·휴지통 대화 제외·메모 취소/저장, 작업공간 통합 6개 동작 테스트 통과.
- 최종 검증: 빌드 성공. PDF 리더 테스트 54개·읽기 보조 작업공간 테스트 8개 통과(각 초기화/정리 포함). 전체 ctest는 저장·색인·재연결·AI·의미 검색 5/7 묶음 통과. 인쇄 테스트는 기존 macOS offscreen 동작에서 60초 시간 초과, 전체 UI는 기존 Main/WebEngine 초기화 SIGSEGV가 유지됩니다. 앞선 변경 전 QML 재현과 같은 오류이며, 리더·작업공간은 별도 실행으로 검증했습니다.
- 마무리: Gloss 모델을 바꾸면 이전 요청을 취소하고 요청 시작 시 언어·모델 설정을 고정합니다. 집중 읽기 중 패널 단축키는 해당 패널을 열며 모드를 종료합니다. 인용 목록 이동 테스트도 확인창 승인 절차를 따릅니다.
