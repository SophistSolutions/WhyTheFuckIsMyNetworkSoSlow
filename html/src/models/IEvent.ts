/*
 *  Something the user says happened, which may matter to how the network does (GET /api/v1/events).
 *  As the backend's Backend/Sources/WebServices/Model.h, Event.
 */
export interface IEvent {
  id?: string; // none for one not stored yet
  when: string; // ISO 8601
  text: string;
  network?: string; // the ID of the network it is about: none if it is about all of them
  learnUsualAgain: boolean; // what is usual on it is learned again from then on
}
